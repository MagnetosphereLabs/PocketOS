#include <PUpdate.h>

#include <Arduino.h>
#include <tusb.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#include <esp_random.h>
#include <FlashUsage.h>
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <mbedtls/platform_util.h>

#if CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
extern "C" bool verifyRollbackLater(void) { return true; }
#endif

namespace PUpdate {
void confirmBoot() {
#if CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
    esp_ota_img_states_t state;
    const esp_partition_t* running = esp_ota_get_running_partition();
    if (running && esp_ota_get_state_partition(running, &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
    }
#endif
}

namespace {
constexpr uint32_t InviteMs = 5u * 60u * 1000u;
constexpr size_t Chunk = 2048;
constexpr uint32_t SlotSize = 0x3f0000;
constexpr char Board[] __attribute__((used)) = "PocketOS.Cardputer-ADV/OTA1";
constexpr uint32_t FirstAddress = 0x10000, SecondAddress = 0x400000;

constexpr char UsbReady[] = "POCKET-UPDATE/1 READY\n";
constexpr char UsbAsk[] = "POCKET-UPDATE/1 KEY?\n";
bool usbKeyIssued;
uint32_t lastOffer;
constexpr size_t Prefix = 44, Header = Prefix + 32;
Snapshot view{};
bool writing;
uint8_t key[8], expected[32], *buffer;
uint32_t since, last, total, written;
size_t have, match;
esp_ota_handle_t ota;
const esp_partition_t* target;
mbedtls_sha256_context sha;

void info(State state, const char* title, const char* line) {
    view.state = state;
    snprintf(view.status, sizeof(view.status), "%s", title);
    snprintf(view.detail, sizeof(view.detail), "%s", line);
    since = last = millis();
}
void code(const uint8_t* bytes) {
    snprintf(view.code, sizeof(view.code), "%02X%02X %02X%02X %02X%02X %02X%02X",
             bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7]);
}
void offerUsb(uint32_t now) {
    if (now - lastOffer < 350 || !Serial || Serial.availableForWrite() < int(sizeof(UsbReady)-1)) return;
    Serial.write(reinterpret_cast<const uint8_t*>(UsbReady),sizeof(UsbReady)-1);
    lastOffer = now;
}
void closeTransport() {
    usbKeyIssued = false;
    if (writing) esp_ota_abort(ota);
    writing = false;
    mbedtls_sha256_free(&sha);
    mbedtls_platform_zeroize(key, sizeof(key));
    free(buffer);
    buffer = nullptr;
}
bool reply(uint8_t byte) {
    return Serial.availableForWrite() > 0 && Serial.write(byte) == 1;
}
void fail(const char* why) {
    if (buffer && have) reply('!');
    closeTransport();
    view.code[0] = 0;
    target = nullptr;
    info(Failed, why, "Esc = Back");
}
void handoffUsb() {
    if (memcmp(buffer, UsbAsk, sizeof(UsbAsk)-1)) {
        fail("Use the latest updater");
        return;
    }
    char line[48];
    int n = snprintf(line, sizeof(line),
                     "POCKET-UPDATE/1 KEY %02X%02X%02X%02X%02X%02X%02X%02X\n",
                     key[0],key[1],key[2],key[3],key[4],key[5],key[6],key[7]);
    bool sent = n > 0 && n < int(sizeof(line)) && Serial && Serial.availableForWrite() >= n &&
                Serial.write(reinterpret_cast<const uint8_t*>(line),size_t(n)) == size_t(n);
    mbedtls_platform_zeroize(line,sizeof(line));
    if (!sent) {
        fail("USB disconnected");
        return;
    }
    have = 0;
    usbKeyIssued = true;
}

bool updaterMarker(const esp_partition_t* loader) {
    const esp_partition_pos_t part{loader->address,loader->size};
    esp_image_metadata_t image{};
    if (esp_image_get_metadata(&part,&image)!=ESP_OK ||
        !image.image_len || image.image_len>loader->size) return false;
    constexpr size_t prefix=sizeof(Board)-sizeof("OTA1");
    constexpr char suffix[]="UPDATER4";
    uint8_t block[512];
    size_t count=0;
    for (size_t at=0;at<image.image_len;at+=sizeof(block)) {
        const size_t left=image.image_len-at;
        const size_t n=left<sizeof(block)?left:sizeof(block);
        if (esp_partition_read(loader,at,block,n)!=ESP_OK) return false;
        for (size_t i=0;i<n;++i) {
            const char expectedByte=count<prefix ? Board[count] : suffix[count-prefix];
            count=block[i]==expectedByte ? count+1 : size_t(block[i]==Board[0]);
            if (count==prefix+sizeof(suffix)-1) return true;
        }
    }
    return false;
}
void startUpdater(const esp_partition_t* live) {
    static constexpr char FilesTag[]="PocketOS.Cardputer-ADV/FILES4";
    if (*static_cast<const volatile char*>(FilesTag)!='P'){fail("Check image");return;}
    const auto* selected=esp_ota_get_boot_partition();
    const auto* loader=esp_partition_find_first(ESP_PARTITION_TYPE_APP,
                                                ESP_PARTITION_SUBTYPE_APP_OTA_1,"updater");
    const auto* files=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                               ESP_PARTITION_SUBTYPE_DATA_FAT,"files");
    esp_ota_img_states_t state;
    if (!files || files->address!=flashusage::filesStart || files->size!=flashusage::filesSize ||
        live->subtype!=ESP_PARTITION_SUBTYPE_APP_OTA_0 ||
        !selected || selected->address!=live->address ||
        !loader || loader->address!=flashusage::updaterStart ||
        loader->size!=flashusage::updaterSize ||
        esp_ota_get_state_partition(live,&state)!=ESP_OK ||
        (state!=ESP_OTA_IMG_VALID && state!=ESP_OTA_IMG_UNDEFINED) ||
        !updaterMarker(loader) || esp_ota_set_boot_partition(loader)!=ESP_OK) {
        fail("Cannot start updater");
        return;
    }

    if (tud_inited()) (void)tud_disconnect();
    info(Restarting, "Opening updater", "Keep Pocket powered on");
}

bool validSlots() {
    const auto* current = esp_ota_get_running_partition();
    const auto* selected = esp_ota_get_boot_partition();
    target = esp_ota_get_next_update_partition(current);
    if (!current || !selected || !target ||
        selected->address != current->address ||
        current->size != SlotSize || target->size != SlotSize) return false;
    return (current->address == FirstAddress && target->address == SecondAddress) ||
           (current->address == SecondAddress && target->address == FirstAddress);
}
void startImage() {
    uint8_t mac[32];
    const auto* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!md || mbedtls_md_hmac(md, key, sizeof(key), buffer, Prefix, mac) != 0 ||
        memcmp(mac, buffer + Prefix, sizeof(mac)) || memcmp(buffer, "POCKOTA1", 8)) {
        fail("USB session changed");
        return;
    }
    mbedtls_platform_zeroize(key, sizeof(key));
    view.code[0] = 0;
    memcpy(&total, buffer + 8, 4);
    memcpy(expected, buffer + 12, 32);
    if (!target || total < 65536 || total > target->size) {
        fail("Wrong image size");
        return;
    }
    mbedtls_sha256_init(&sha);
    if (mbedtls_sha256_starts_ret(&sha, 0) ||
        esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &ota) != ESP_OK) {
        fail("Cannot open spare slot");
        return;
    }
    writing = true;
    have = 0;
    info(Receiving, "Updating Pocket OS", "Keep power connected");
    if (!reply('R')) fail("Sender disconnected");
}
void writeChunk() {
    if (!written && (have < 14 || buffer[0] != 0xe9 ||
                     buffer[12] != 9 || buffer[13] != 0)) {
        fail("Expected ESP32-S3 app");
        return;
    }

    if (esp_ota_write(ota, buffer, have) != ESP_OK ||
        esp_partition_read(target, written, buffer, have) != ESP_OK ||
        mbedtls_sha256_update_ret(&sha, buffer, have)) {
        fail("Flash write failed");
        return;
    }
    for (size_t i = 0; i < have && match < sizeof(Board)-1; ++i) {
        if (buffer[i] == Board[match]) ++match;
        else match = buffer[i] == Board[0] ? 1 : 0;
    }
    written += have;
    view.percent = static_cast<uint8_t>((written * 100u) / total);
    if (written < total) {
        have = 0;
        if (!reply('+')) fail("Sender disconnected");
        return;
    }
    uint8_t digest[32];
    if (mbedtls_sha256_finish_ret(&sha, digest) ||
        memcmp(digest, expected, sizeof(expected)) || match != sizeof(Board)-1) {
        fail("Wrong or damaged image");
        return;
    }
    const esp_err_t valid = esp_ota_end(ota);
    writing = false;
    if (valid != ESP_OK) {
        fail("Invalid app image");
        return;
    }
    if (!reply('V')) {
        fail("Sender disconnected");
        return;
    }
    closeTransport();
    code(digest);
    info(Review, "Check the code", "Match it in your browser");
}
}

void prepareUsb() {

    const auto* live = esp_ota_get_running_partition();
    if (!live || live->address != FirstAddress || live->size != flashusage::osSize)
        Serial.setRxBufferSize(2304);
}

void cancel() {
    if (view.state == Restarting) return;
    closeTransport();
    target = nullptr;
    view = {};
}

void begin() {
    if (view.state == Restarting) return;
    cancel();
    have = match = written = total = 0;

    const auto* live = esp_ota_get_running_partition();
    if (live && live->address==FirstAddress && live->size==flashusage::osSize) {
        startUpdater(live);
        return;
    }
    if (live && live->address == FirstAddress && live->size == 2u*SlotSize) {
        info(Browser, "mglabs.dev/pocket", "Connect & update");
        return;
    }
    if (!validSlots()) {
        info(Failed, "New layout required", "Back up & install with G0");
        return;
    }

    if (Serial.setRxBufferSize(2304) < Chunk) {
        fail("USB buffer unavailable");
        return;
    }
    for (int i = 0; i < 2304 && Serial.available() > 0; ++i) Serial.read();
    info(Waiting, "Go to mglabs.dev/pocket", "Connect & update");
    lastOffer = since - 350;
    buffer = static_cast<uint8_t*>(malloc(Chunk));
    if (!buffer) {
        fail("Low memory");
        return;
    }
    esp_fill_random(key, sizeof(key));
}

void tick() {
    const uint32_t now = millis();
    if (view.state == Browser) {
        if (now - since >= InviteMs) cancel();
        return;
    }
    if (view.state == Restarting) {
        if (now - since > 400) ESP.restart();
        return;
    }
    if (view.state == Review) {
        if (now - since > 120000) fail("Approval expired");
        return;
    }
    if (view.state != Waiting && view.state != Receiving) return;

    const bool inviting = view.state == Waiting && !usbKeyIssued && !have;
    if (inviting && now - since >= InviteMs) {
        cancel();
        return;
    }
    if ((writing && now - since > 600000u) || (!inviting && now - last > 15000u)) {
        fail("Transfer timed out");
        return;
    }
    const int ready = Serial.available();
    if (ready <= 0) {
        if (inviting) offerUsb(now);
        return;
    }
    const bool requesting = !usbKeyIssued;
    const size_t need = requesting ? sizeof(UsbAsk)-1 :
                        !writing ? Header : (total - written < Chunk ? total - written : Chunk);
    const size_t ask = size_t(ready) > need - have ? need - have : size_t(ready);
    int n = int(Serial.read(buffer + have, ask));
    if (n <= 0) return;
    last = now;
    have += n;
    if (have != need) return;
    if (requesting) handoffUsb();
    else if (!writing) startImage();
    else writeChunk();
}

Snapshot snapshot() { return view; }

void approve() {
    if (view.state != Review || !target || millis() - since < 1000) return;
    if (millis() - since > 120000 || esp_ota_set_boot_partition(target) != ESP_OK) {
        fail("Boot switch refused");
        return;
    }
    target = nullptr;
    view.code[0] = 0;
    info(Restarting, "Update installed", "Restarting Pocket");
}
}
