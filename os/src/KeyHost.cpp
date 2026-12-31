#include "KeyHost.h"
#include "HardwareProfile.h"
#include <Arduino.h>
#include <USB.h>
#include <USBHID.h>
#include <tusb.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include <esp_heap_caps.h>
#include <nvs_flash.h>
#ifdef ARDUINO_ARCH_ESP32
#include "BondStore.h"
#endif
#include <atomic>
#include <cstdio>
#include <new>

#if ARDUINO_USB_MODE || !CONFIG_TINYUSB_HID_ENABLED
#error "Pocket Keyboard requires native USB OTG and TinyUSB HID"
#endif

extern "C" void pocket_prepare_pairing();
extern "C" void pocket_continue_pairing();

namespace keyhost {
namespace {
constexpr uint8_t reportID = 1;

uint8_t descriptor[] = { TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(reportID)) };

constexpr uint8_t pointerID = 2;
uint8_t radioDescriptor[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(reportID)),
    0x05,0x01, 0x09,0x02, 0xA1,0x01, 0x85,pointerID,
    0x09,0x01, 0xA1,0x00,
    0x05,0x09, 0x19,0x01, 0x29,0x02, 0x15,0x00, 0x25,0x01,
    0x75,0x01, 0x95,0x02, 0x81,0x02,
    0x75,0x06, 0x95,0x01, 0x81,0x03,
    0x05,0x01, 0x09,0x30, 0x09,0x31,
    0x16,0x01,0x80, 0x26,0xFF,0x7F,
    0x75,0x10, 0x95,0x02, 0x81,0x06,
    0x09,0x38, 0x15,0x81, 0x25,0x7F,
    0x75,0x08, 0x95,0x01, 0x81,0x06, 0xC0,0xC0
};
struct Packet {
    uint8_t mods;
    uint8_t reserved;
    uint8_t keys[6];
};
static_assert(sizeof(Packet) == 8, "HID keyboard input report");

class KeyboardInterface final : public USBHIDDevice {
public:
    USBHID bus;
    KeyboardInterface() { bus.addDevice(this, sizeof(descriptor)); }
    uint16_t _onGetDescriptor(uint8_t *dst) override {
        memcpy(dst, descriptor, sizeof(descriptor));
        return sizeof(descriptor);
    }
};

KeyboardInterface wired;

struct Motion {uint8_t buttons,xLow,xHigh,yLow,yHigh;int8_t wheel;};
static_assert(sizeof(Motion)==6,"BLE mouse input report");
int clampAxis(int x) {return x>32767?32767:x< -32767?-32767:x;}
Packet motion(int x,int y,uint8_t buttons,int wheel){
    const uint16_t a=uint16_t(clampAxis(x)), b=uint16_t(clampAxis(y));
    const Motion report{buttons,uint8_t(a),uint8_t(a>>8),uint8_t(b),uint8_t(b>>8),
                        int8_t(wheel>127?127:wheel< -127?-127:wheel)};
    Packet packet{};
    memcpy(&packet,&report,sizeof(report));
    return packet;
}
int unpack(uint8_t lo,uint8_t hi) {return int(lo)+256*int(hi)-(hi&128?65536:0);}
enum class Route { None, Wired, Radio, Mouse };
Route route = Route::None;
Packet previous = {};

Packet unsent[4]{};
unsigned queuedReports=0;
uint32_t stalledAt=0, retryAt=0;
void flushQueue(){
    while (queuedReports) unsent[--queuedReports]={};
}
constexpr uint32_t windowMs = 90000;
constexpr int disconnected = -1;
std::atomic<int> connection{disconnected};
constexpr uint32_t decisionMs=20000;
std::atomic<uint32_t> pending{0}, approved{0}, requestedAt{0};
std::atomic<bool> listening{false}, mouseMode{false}, full{false};

uint32_t sequence = 0;
std::atomic<bool> shortMemory{false};
std::atomic<bool> secure{false}, subscribed{false}, discoverable{false};
std::atomic<uint32_t> wirelessEpoch{0}, cableEpoch{0};
uint32_t activeEpoch = 0, opened = 0;
bool started = false;
bool heldGate = false;
bool neutralWired = false, neutralRadio = false;
uint32_t nextRetry = 0;
uint8_t charge = 255;
NimBLEServer *server = nullptr;
NimBLECharacteristic *input = nullptr, *mouseInput = nullptr;
NimBLEHIDDevice *hid = nullptr;

void usbEvent(void *, esp_event_base_t, int32_t event, void *) {
    if (event == ARDUINO_USB_STOPPED_EVENT || event == ARDUINO_USB_SUSPEND_EVENT ||
        event == ARDUINO_USB_STARTED_EVENT) ++cableEpoch;
}

void clearLink() {
    ++wirelessEpoch;
    secure = false;
    subscribed = false;
    pending = 0;
    approved = 0;
    full = false;
    listening = false;
    connection = disconnected;
}

bool same(const ble_addr_t &, const ble_addr_t &);
int readPeers(ble_addr_t *);
bool encrypted(const ble_gap_conn_desc& d) {
    return d.sec_state.encrypted && d.sec_state.key_size==16;
}
class LinkEvents final : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *s, ble_gap_conn_desc *d) override {
        int expected = disconnected;
        if (!discoverable.load() || !connection.compare_exchange_strong(expected, d->conn_handle)) {
            s->disconnect(d->conn_handle);
            return;
        }
        ++wirelessEpoch;
        NimBLEDevice::startSecurity(d->conn_handle);
    }

    void onAuthenticationComplete(ble_gap_conn_desc *d) override {
        if (connection.load() != d->conn_handle) return;

        if (!listening || !encrypted(*d) || pending ||
            (!approved && !d->sec_state.bonded)) {
            secure = false;
            server->disconnect(d->conn_handle);
            return;
        }
        secure = true;
        discoverable = false;

        if (mouseMode && d->conn_itvl>12)
            server->updateConnParams(d->conn_handle, 6, 12, 0, 400);
    }

    void onDisconnect(NimBLEServer *, ble_gap_conn_desc *d) override {
        if (connection.load() != d->conn_handle) return;
        discoverable = false;
        clearLink();
    }
} linkEvents;

class Subscriptions final : public NimBLECharacteristicCallbacks {
    void onSubscribe(NimBLECharacteristic *c, ble_gap_conn_desc *d, uint16_t flags) override {
        if (connection.load() != d->conn_handle) return;
        if (c!=(mouseMode.load()?mouseInput:input)) return;
        subscribed = (flags & 1) != 0;
        if (!subscribed.load()) ++wirelessEpoch;
    }
} subscriptions;

bool send(Route destination, const Packet &packet) {
    if (destination == Route::Wired) {
        return usbConnected() && wired.bus.SendReport(reportID, &packet, sizeof(packet), 15);
    }
    if ((destination!=Route::Radio && destination!=Route::Mouse) ||
        (destination==Route::Mouse)!=mouseMode.load() || !bleReady()) return false;
    const int id = connection.load();
    ble_gap_conn_desc desc{};
    if (id < 0 || ble_gap_conn_find(id, &desc) || !encrypted(desc)) return false;

    const bool mouse=destination==Route::Mouse;
    auto *mbuf=ble_hs_mbuf_from_flat(&packet,mouse?sizeof(Motion):sizeof(Packet));
    return mbuf && ble_gatts_notify_custom(id,(mouse?mouseInput:input)->getHandle(),mbuf)==0;
}

bool current() {
    if (route == Route::Wired) return usbConnected() && activeEpoch == cableEpoch.load();
    return route==(mouseMode.load()?Route::Mouse:Route::Radio) &&
           bleReady() && activeEpoch == wirelessEpoch.load();
}

void closeGate(bool retry = false) {
    flushQueue();
    if (retry && route == Route::Wired) neutralWired = true;
    if (retry && (route==Route::Radio || route==Route::Mouse)) neutralRadio = true;
    route = Route::None;
    heldGate = false;
    previous = {};
}
}

extern "C" int pocket_advertising() {
    return listening && discoverable && connection==disconnected;
}
extern "C" void pocket_ble_shortage(){shortMemory=true;}
bool memoryShort(){return shortMemory;}
static bool room(size_t total,size_t block){
    constexpr uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    if (heap_caps_get_free_size(caps)>=total*1024 &&
        heap_caps_get_largest_free_block(caps)>=block*1024) return true;
    shortMemory=true;
    return false;
}
extern "C" int pocket_host_room(){return room(18,5);}

extern "C" uint32_t pocket_request(uint16_t id) {
    if (!listening || !discoverable || secure || pending || approved || connection!=id)
        return 0;
    ble_gap_conn_desc d{};
    ble_addr_t peers[maxDevices]{};
    if (ble_gap_conn_find(id,&d)) return 0;
    const int count=readPeers(peers);
    if (count<0) return 0;
    bool replacing=count==maxDevices;
    for (int n=0; n<count; ++n)
        if (same(peers[n],d.peer_id_addr)) replacing=false;
    full=replacing;
    requestedAt=millis();
    if (!++sequence) ++sequence;
    pending=sequence;
    return sequence;
}

extern "C" int pocket_authorized(uint16_t id,uint32_t ticket) {
    return ticket && ticket==approved && !pending && listening && discoverable &&
           connection==id && millis()-requestedAt.load()<decisionMs;
}
void begin() {
    wired.bus.begin();
    USB.onEvent(usbEvent);
    USB.begin();
}

bool usbConnected() { return bool(USB) && tud_ready(); }
bool bleOn() { return started; }
bool bleConnected() { return started && listening.load() && secure.load() && connection.load() >= 0; }
bool bleReady() { return bleConnected() && subscribed.load(); }
bool pairing() { return started && discoverable.load(); }
uint32_t consentID() {return pairing() ? pending.load() : 0;}
bool consentPending(){return consentID()!=0;}
bool bondsFull(){return consentPending() && full;}
void consent(uint32_t token,bool accept) {
    if (!token || !pairing() || !pending.compare_exchange_strong(token,0)) return;
    if (!accept || millis()-requestedAt.load()>=decisionMs) {
        cancelPair();
        return;
    }
    approved=token;
    pocket_continue_pairing();
}

bool setBLE(bool enabled) {
    shortMemory=false;
    if (started == enabled) return true;
    if (!enabled) {
        cancelPair();
        NimBLEDevice::deinit(true);
        if (NimBLEDevice::getInitialized()) return false;
        started = false;
        delete hid;
        hid = nullptr;
        mouseInput = input = nullptr;
        server = nullptr;
        clearLink();
        return true;
    }

    if (!room(48,16) || nvs_flash_init()!=ESP_OK || NimBLEDevice::getInitialized()) return false;
    try { NimBLEDevice::init("Pocket Keyboard"); }
    catch(const std::bad_alloc&){ shortMemory=true;return false; }
    if (!NimBLEDevice::getInitialized()) return false;
    auto unwind=[](){
        discoverable=false;
        NimBLEDevice::deinit(true);
        delete hid;
        hid=nullptr;
        server=nullptr;
        mouseInput=input=nullptr;
        clearLink();
        return false;
    };

    if (!room(14,3)) return unwind();
    try {
        pocket_prepare_pairing();
        NimBLEDevice::setSecurityAuth(true, false, true);
        NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
        server = NimBLEDevice::createServer();
        if (!server) return unwind();
        server->setCallbacks(&linkEvents, false);
        server->advertiseOnDisconnect(false);
        hid = new (std::nothrow) NimBLEHIDDevice(server);
        if (!hid) {shortMemory=true;return unwind();}
        hid->manufacturer("Pocket");
        hid->pnp(2, USB.VID(), USB.PID(), 0x0101);
        hid->hidInfo(0, 2);
        if(pocketboard::adv()) hid->reportMap(radioDescriptor, sizeof(radioDescriptor));
        else hid->reportMap(descriptor, sizeof(descriptor));
        input = hid->inputReport(reportID);
        if (!input) return unwind();
        input->setCallbacks(&subscriptions);
        uint8_t zero[8] = {};
        input->setValue(zero, sizeof(zero));
        auto *output = hid->outputReport(reportID);
        if (!output) return unwind();
        output->setValue(zero, 1);
        if(pocketboard::adv()){
            mouseInput=hid->inputReport(pointerID);
            if (!mouseInput) return unwind();
            mouseInput->setCallbacks(&subscriptions);
            mouseInput->setValue(zero,sizeof(Motion));
        }
        if (charge <= 100) hid->setBatteryLevel(charge);
        if (!hid->deviceInfo()->start() || !hid->hidService()->start() ||
            !hid->batteryService()->start()) return unwind();
        server->start();
        if (memoryShort() || !input->getHandle() || input->getHandle()==0xffff) return unwind();
        if (mouseInput && (!mouseInput->getHandle() || mouseInput->getHandle()==0xffff ||
            mouseInput->getHandle()==input->getHandle())) return unwind();
        auto *adv = NimBLEDevice::getAdvertising();
        if (!adv) return unwind();
        adv->setAppearance(0x03c1);
        adv->addServiceUUID(hid->hidService()->getUUID());
        adv->setScanResponse(true);
        if (!room(8,3)) return unwind();
    } catch(const std::bad_alloc&){ shortMemory=true;return unwind(); }
    started = true;
    return true;
}

void battery(uint8_t percent) {
    if (percent > 100 || percent == charge) return;
    charge = percent;
    if (started) {
        hid->setBatteryLevel(charge);
        if (bleConnected()) hid->batteryLevel()->notify();
    }
}

bool pair(bool mouse) {
    if (mouse && !pocketboard::adv()) return false;
    if (pairing()) return mouse==mouseMode.load();
    if (!setBLE(true) || connection.load()>=0 || !room(8,3)) return false;
    opened=millis();
    mouseMode=mouse;
    neutralRadio=false;
    approved=0;
    pending=0;
    listening=true;
    discoverable=true;
    try { if (NimBLEDevice::startAdvertising()) return true; }
    catch (const std::bad_alloc&) {}
    discoverable=false;
    listening=false;
    return false;
}
void cancelPair() {
    if (!started) return;
    if (route==Route::Radio || route==Route::Mouse) leave();
    listening=false;
    discoverable=false;
    pending=0;
    approved=0;
    secure=false;
    neutralRadio=false;
    NimBLEDevice::stopAdvertising();
    const int id=connection.load();
    if (id>=0) server->disconnect(id);
}
namespace {
static_assert(maxDevices == CONFIG_BT_NIMBLE_MAX_BONDS, "Check the paired-device list capacity");
#if CONFIG_BT_NIMBLE_HOST_BASED_PRIVACY || !CONFIG_BT_NIMBLE_NVS_PERSIST
#error "Recheck offline bond storage when changing NimBLE persistence or privacy mode"
#endif
bool same(const ble_addr_t &a, const ble_addr_t &b) {
    return a.type == b.type && !memcmp(a.val, b.val, sizeof(a.val));
}
bool valid(const ble_addr_t &a) {

    constexpr uint8_t zeros[6]{};
    return a.type <= 1 && memcmp(a.val, zeros, sizeof(zeros));
}
Device describe(const ble_addr_t &peer, bool connected = false) {
    Device result{{}, peer.type, connected};
    const auto *a = peer.val;
    snprintf(result.address, sizeof(result.address), "%02X:%02X:%02X:%02X:%02X:%02X",
             a[5], a[4], a[3], a[2], a[1], a[0]);
    return result;
}

int offlinePeers(ble_addr_t *peers, const ble_addr_t *remove = nullptr) {
    if (started || NimBLEDevice::getInitialized() || (remove && !valid(*remove))) return -1;
    nvs_handle_t handle;
    auto status = nvs_open("nimble_bond", remove ? NVS_READWRITE : NVS_READONLY, &handle);
    if (status == ESP_ERR_NVS_NOT_FOUND && !remove) return 0;
    if (status != ESP_OK) return -1;
    struct Close { nvs_handle_t handle; ~Close(){ nvs_close(handle); } } closer{handle};
    constexpr int maxCccds = CONFIG_BT_NIMBLE_MAX_CCCDS;
    char pending[maxCccds + 2 * maxDevices][16];
    int n = 0, erase = 0;

    for (int group = remove ? 0 : 2; group < 3; ++group) {
        const char *prefix = group == 0 ? "cccd_sec" : group == 1 ? "peer_sec" : "our_sec";
        const int limit = group == 0 ? maxCccds : maxDevices;
        for (int i = 1; i <= limit; ++i) {
            char key[16]{};
            snprintf(key, sizeof(key), "%s_%d", prefix, i);
            ble_store_value value{};
            const size_t expected = group == 0 ? sizeof(value.cccd) : sizeof(value.sec);
            size_t size = expected;
#ifdef ARDUINO_ARCH_ESP32
            status = pocket_bond_read(handle, key, &value, &size);
#else
            status = nvs_get_blob(handle, key, &value, &size);
#endif
            ble_addr_t peer{};
            if (status == ESP_OK && size == expected)
                peer = group == 0 ? value.cccd.peer_addr : value.sec.peer_addr;

            auto *raw = reinterpret_cast<volatile uint8_t *>(&value);
            for (size_t k = 0; k < sizeof(value); ++k) raw[k] = 0;
            if (status == ESP_ERR_NVS_NOT_FOUND) continue;
            if (status != ESP_OK || size != expected || !valid(peer)) return -1;
            if (remove && same(peer, *remove)) memcpy(pending[erase++], key, sizeof(key));
            if (group == 2) {
                int j = 0;
                while (j < n && !same(peers[j],peer)) ++j;
                if (j == n) peers[n++] = peer;
            }
        }
    }
    if (!remove) return n;
    bool found = false;
    for (int i = 0; i < n; ++i) if (same(peers[i], *remove)) found = true;
    if (!found || !erase) return -1;
    for (int i = 0; i < erase; ++i)
        if (nvs_erase_key(handle, pending[i]) != ESP_OK) return -1;
    return nvs_commit(handle) == ESP_OK ? 0 : -1;
}
int readPeers(ble_addr_t *peers) {
    if (!started) return offlinePeers(peers);
    int n = 0;
    if (ble_store_util_bonded_peers(peers, &n, maxDevices) || n < 0 || n > maxDevices) return -1;
    for (int i = 0; i < n; ++i) if (!valid(peers[i])) return -1;
    return n;
}
}

bool peerAddress(char *out18) {
    if (!out18) return false;
    *out18=0;
    const int id=connection.load();
    ble_gap_conn_desc d{};
    if (!consentPending() || id<0 || ble_gap_conn_find(id,&d)) return false;
    memcpy(out18,describe(d.peer_id_addr).address,18);
    return true;
}
int savedDevices(Device *out) {
    if (!out) return -1;
    ble_addr_t peers[maxDevices]{};
    const int n = readPeers(peers);
    const int id = connection.load();
    ble_gap_conn_desc d{};
    const bool online = bleConnected() && id >= 0 && !ble_gap_conn_find(id, &d);
    for (int i = 0; i < n; ++i)
        out[i] = describe(peers[i], online && same(peers[i], d.peer_id_addr));
    return n;
}

bool forget(const Device &device) {
    if (pairing()) return false;
    ble_addr_t peers[maxDevices]{};
    const int n = readPeers(peers);
    for (int i = 0; i < n; ++i) {
        const auto peer = peers[i];
        if (peer.type != device.type ||
            memcmp(describe(peer).address, device.address, sizeof(device.address))) continue;
        if (started) {
            const int id = connection.load();
            ble_gap_conn_desc d{};
            if (id >= 0 && (!secure.load() || ble_gap_conn_find(id, &d))) return false;
            const bool linked = id >= 0 && same(peer, d.peer_id_addr);
            if (linked && (route==Route::Radio || route==Route::Mouse)) leave();

            if (!NimBLEDevice::deleteBond(NimBLEAddress(peer))) return false;
            if (linked && connection.load() == id) secure = false;
        } else if (offlinePeers(peers, &peer) < 0) return false;
        const int remaining = readPeers(peers);
        if (remaining != n - 1) return false;
        for (int j = 0; j < remaining; ++j) if (same(peer, peers[j])) return false;
        return true;
    }
    return false;
}
void update() {
    if (pairing()) {
        const bool requested=pending || approved;
        if (millis()-(requested?requestedAt.load():opened) >= (requested?decisionMs:windowMs))
            cancelPair();
    }
    if (route != Route::None && !current()) closeGate(true);
    if (queuedReports && (route==Route::Radio || route==Route::Mouse)) {
        const uint32_t at=millis();
        if (at-stalledAt >= 150) leave();
        else if (int32_t(at-retryAt)>=0) {
            retryAt=at+8;
            if (current() && send(route,unsent[0])) {
                for (unsigned i=1;i<queuedReports;++i) unsent[i-1]=unsent[i];
                unsent[--queuedReports]={};
            }
        }
    }

    if ((neutralWired || neutralRadio) && int32_t(millis() - nextRetry) >= 0) {
        nextRetry = millis() + 100;
        if (neutralWired && usbConnected()) neutralWired = !send(Route::Wired, {});
        if (neutralRadio && bleReady()) neutralRadio = !send(mouseMode?Route::Mouse:Route::Radio, {});
    }
}
bool active() { return current(); }
bool focus(bool usb) {
    leave();
    const Route desired = usb ? Route::Wired : mouseMode?Route::Mouse:Route::Radio;
    activeEpoch = usb ? cableEpoch.load() : wirelessEpoch.load();
    if (!send(desired, {})) return false;
    if (usb) neutralWired = false;
    else neutralRadio = false;
    route = desired;

    heldGate = true;
    return current();
}
void leave() {
    bool released = current() && send(route, {});
    closeGate(!released);
}
void pauseTyping() {
    flushQueue();
    previous={};
    heldGate=true;
    if (!current() || !send(route,{})) closeGate(true);
}

void pointer(int dx,int dy,uint8_t buttons,int8_t wheel) {
    if (route!=Route::Mouse) return;
    if (!current()) { closeGate(true);return; }
    buttons&=3;
    if (heldGate) {
        if (!buttons && !wheel) heldGate=false;
        return;
    }
    if (!dx && !dy && !wheel && buttons==previous.mods) return;
    Packet p=motion(dx,dy,buttons,wheel);
    if (!queuedReports && send(route,p)) {previous=p;return;}
    if (!current()) {closeGate(true);return;}
    if (queuedReports && unsent[queuedReports-1].mods==buttons) {
        Motion tail;
        memcpy(&tail,&unsent[queuedReports-1],sizeof(tail));
        p=motion(unpack(tail.xLow,tail.xHigh)+clampAxis(dx),
                 unpack(tail.yLow,tail.yHigh)+clampAxis(dy),buttons,tail.wheel+wheel);
        unsent[queuedReports-1]=p;
    } else {
        if (queuedReports>=4) {leave();return;}
        if (!queuedReports) {stalledAt=millis();retryAt=stalledAt+8;}
        unsent[queuedReports++]=p;
    }
    previous=p;
}
void report(uint8_t modifiers, const uint8_t *usages, size_t count) {
    if (route==Route::Mouse) return;
    if (!current()) { closeGate(true); return; }
    if (heldGate) {
        if (!modifiers && !count) heldGate = false;
        return;
    }
    Packet p = {};
    p.mods = modifiers;
    size_t n = 0;
    for (size_t i = 0; i < count && n < 6; ++i) {
        uint8_t u = usages[i];
        if (u < 4 || u > 0x65) continue;
        if (!memchr(p.keys, u, n)) p.keys[n++] = u;
    }
    if (!memcmp(&previous, &p, sizeof(p))) return;
    if (!queuedReports && send(route, p)) { previous=p; return; }
    if (route!=Route::Radio || !current() || queuedReports>=4) { leave(); return; }
    if (!queuedReports) { stalledAt=millis();retryAt=stalledAt+8; }
    unsent[queuedReports++]=p;
    previous=p;
}

void tapUsage(uint8_t usage, uint8_t modifiers) {
    if (route==Route::Mouse || !current() || usage < 4 || usage > 0x65) return;
    heldGate = false;
    report(modifiers, &usage, 1);
    report(0, nullptr, 0);
}

void tap(uint8_t ascii, uint8_t modifiers) {
    if (ascii >= 128) return;
    static constexpr uint8_t map[128][2] = { HID_ASCII_TO_KEYCODE };
    if (ascii == '\r') ascii = '\n';
    if (ascii == 27) return tapUsage(0x29, modifiers);
    if (ascii == 127) return tapUsage(0x4c, modifiers);
    tapUsage(map[ascii][1], modifiers | (map[ascii][0] ? 2 : 0));
}
}
