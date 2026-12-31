.. |pocketos| image:: images/pocketos.png
   :alt: PocketOS 1.0 Beta 1 by MG Labs for the M5Stack Cardputer
   :target: https://mglabs.dev/pocket

|pocketos|

.. _guide:

**PocketOS** is an operating system for the original M5Stack Cardputer, Cardputer v1.1 and Cardputer-ADV. Take notes, play music, set alarms and run a terminal from the keyboard. Go online to call a friend, or use a LoRa Cap on the ADV to send a message without Wi-Fi.

`Open the installer <https://mglabs.dev/pocket>`__ ·  `Controls <Everyday controls_>`__ ·  `Passwords`_ ·  `Messages <Messages and Phone_>`__ ·  `LoRa <LoRa messaging_>`__ ·  `External displays`_ ·  `Backups <Backups and recovery_>`__ ·  `Self-host <Self-host the backend_>`__

.. raw:: html

   <details><summary><strong>All sections</strong></summary>

**Getting started** ·  `Install PocketOS`_ ·  `Everyday controls`_ ·  `Set a passcode`_ ·  `Sync the clock`_ ·  `Sleep and wake`_

**Apps** ·  `Passwords`_ ·  `Scan a password with your phone`_ ·  `Set up an authenticator`_ ·  `Messages and Phone`_ ·  `Join a server`_

**Radio** ·  `Send your first radio message`_ ·  `MeshCore`_ ·  `Meshtastic`_ ·  `Direct messages and delivery`_

**Displays** ·  `Choose a profile`_ ·  `Adjust the picture`_ ·  `Wiring and automatic detection`_ ·  `Play Marble on a larger screen`_

**Recovery** ·  `Backups and recovery`_ ·  `Restore a backup`_ ·  `Update through Settings`_ ·  `Factory reset`_ ·  `Format a microSD card`_

**Privacy** ·  `Security and privacy`_ ·  `End-to-end encryption`_ ·  `What the server sees`_ ·  `How the keys work`_

**System** ·  `Inside PocketOS`_ ·  `CPU scheduling`_ ·  `Memory and applications`_ ·  `What runs during standby`_

**Developers** ·  `How the backend works`_ ·  `Self-host the backend`_ ·  `Repository guide`_ ·  `License`_

.. raw:: html

   </details>

Install PocketOS
----------------

Open the `web installer <https://mglabs.dev/pocket>`__ in desktop Chrome or Edge. You’ll need a USB-C data cable. One installer covers all three models. For voice memos, extra storage and virtual memory, use a 32 GB FAT32 microSD card.

**Install replaces everything in internal storage.** Save anything you need first. Leave your card inserted if you want the installer to back up managed card files. Copy other card files separately.

1. Unplug USB and switch the Cardputer **off**. Read the terms to the end. If you agree, check the box and click **Continue**.
2. Choose **Install → Back up & install**. If prompted, set a backup password, select **Protect backups**, then click **Back up & install** again.
3. Wait for the browser’s device list. Hold :kbd:`G0` as you plug in USB-C. Release :kbd:`G0`, select the Cardputer and click **Connect**.
4. Keep the switch off and the cable connected until verification finishes. A blank screen is normal. Unplug the cable and switch on with :kbd:`G0` released.

.. |first-install| image:: images/first-install.png
   :alt: Switch off with USB unplugged. Select Back up & install. Hold G0 while connecting USB, then release it and choose the Cardputer.

|first-install|

**No device in the list?** Try a cable that transfers data, close serial monitors and repeat step 3. A charging cable can power the Cardputer without connecting it to the browser.

How the web installer works
~~~~~~~~~~~~~~~~~~~~~~~~~~~

The page contains the firmware. Your browser connects directly to the Cardputer over USB using Web Serial. It makes and checks a local backup, writes the firmware and verifies the result. The backup stays on your computer. Download a copy if you plan to clear your browser data.

First start
~~~~~~~~~~~

Choose your display name, set a device passcode and connect to Wi-Fi if you want online features. You can skip these steps and return to them later. To get accurate alarms and sign-in codes, `sync the clock`_.

.. |first-boot| image:: images/first-boot.png
   :alt: The setup screens ask for your display name, a passcode of 4 to 32 characters and a Wi-Fi network.

|first-boot|

Everyday controls
-----------------

On Home, use the orange arrows to move between apps. Press :kbd:`Enter` or :kbd:`A` to open one. :kbd:`Esc` goes back. Look along the bottom of the screen for shortcuts that change with the app.

.. |key-map| image:: images/key-map.png
   :alt: Cardputer-ADV keyboard with Esc at the upper left and Enter above Space on the right. Space opens app search from Home.

|key-map|

**Try a calculation.** Press :kbd:`Space` on Home, type ``calc`` and press :kbd:`Enter`. Try ``18% tip on 42.5`` in Calculator.

Notifications and Control Center
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. |g0-controls| image:: images/g0-controls.png
   :alt: Tap G0 for notifications. Hold G0 to open Control Center.

|g0-controls|

**Tap** :kbd:`G0` to check notifications. Press :kbd:`Enter` to open an alert or :kbd:`Esc` to return.

**Hold** :kbd:`G0` to open Control Center. Move left or right to a control, then up or down to adjust it. Press :kbd:`A` on Media Volume for separate media, notification and call levels.

Notes, music and files
~~~~~~~~~~~~~~~~~~~~~~

* **Make a checklist.** Open **Utilities → Notes → New note → Checklist**. Name the list, press :kbd:`Enter` between items and :kbd:`Esc` when finished. Select an item and press :kbd:`Enter` to check it off.
* **Import music.** Open **Utilities → Pocket Music → Connect to PC**. Copy songs to **POCKETMUSIC**, then eject it on the computer. Open Songs and press :kbd:`Enter` to play. Press :kbd:`Space` to pause and :kbd:`←` or :kbd:`→` to skip.
* **Move files.** Insert a FAT32 microSD card. Open **Utilities → USB Drive**, press :kbd:`Enter` and connect USB-C. Copy files using **POCKETDRIVE**. Eject the drive before unplugging.

Set a passcode
~~~~~~~~~~~~~~

Open **Settings → Power → Passcode**. Choose a passcode of 4 to 32 characters and type it again to confirm. If you already have one, enter it first. Use a unique passcode.

You’ll use it at startup and when opening saved logins. The **backup password** you choose in the browser protects your backups. Keep both. You may need them when you restore a backup.

Sync the clock
~~~~~~~~~~~~~~

Leave the Cardputer on and connect USB-C. Open **Settings → Date & time → Sync via USB** on the device, then **Clock → Connect & sync** in the installer. This sets the time and current UTC offset without changing the firmware. Check the clock before using reminders, authenticator codes or online services.

Sleep and wake
~~~~~~~~~~~~~~

On a new installation, the screen starts to dim after **30 seconds** and goes dark 15 seconds later. A dark screen doesn’t mean the device is asleep. With no work keeping it busy, PocketOS enters standby after **10 more minutes** in the dark.

.. |sleep-timing| image:: images/sleep-timing.png
   :alt: Default timing from last input. Dimming starts at 30 seconds. The screen turns off at 45 seconds. If idle, the device can sleep at 10 minutes 45 seconds.

|sleep-timing|

- **Change the timeout** in **Settings → Power → Screen timeout**. Choosing **Never** also disables automatic standby.
- **Wake the device** by pressing and releasing a key. The wake key won’t type into your app. On the ADV you can also turn on **Settings → Power → Raise to wake**. Set it down for a few seconds, then pick it up.
- **Still using power?** Music playback, an active LoRa session or a file transfer can keep the processor running with the screen off. Leave Messages to stop listening on LoRa.

If the battery runs flat, leave the switch on and connect USB-C. The screen may stay dark for a while. Press a key to check the charge. PocketOS starts again once the battery can power the device.

`↑ Back to guide <guide_>`__

Passwords
---------

Open **Utilities → Passwords**. Choose **Generator** to create a password without setting a passcode. To save logins or authenticator keys, `set a passcode`_ first.

Save a login
~~~~~~~~~~~~

1. Choose **Saved logins** and enter your device passcode. Select **New login**.
2. Give it a name you’ll recognize. Add the username if you want to save it.
3. Enter your password or choose **Generate password**. The generator starts at 24 characters. Press :kbd:`G` for a different result or :kbd:`Enter` to use it. The spacing just makes it easier to read.
4. Choose **Save entry**. To change or remove a login later, open it and choose **Edit entry**.

Scan a password with your phone
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Open a saved login and select **Show password**. Press :kbd:`Q` to show a QR code. You’ve already unlocked the collection, so there’s no second prompt. Scan it with your phone. Press :kbd:`Q` again to return to text. Press :kbd:`Enter` or :kbd:`Esc` to hide it.

.. |password-qr| image:: images/password-qr.png
   :alt: Example password shown as text and as a QR code. Press Q to switch between them.

|password-qr|

**The code contains the password itself.** If you’re mirroring the display, anyone who can see either screen can scan it. Both views hide after 20 seconds without input. Leaving Passwords, switching off the screen or waiting a minute without input closes the collection.

Set up an authenticator
~~~~~~~~~~~~~~~~~~~~~~~

1. On the website you’re signing into, add an authenticator app. Look for **Can’t scan?** or **Setup key** beside its QR code.
2. On the Cardputer, choose **Passwords → Authenticator → Add authenticator**. Enter the long setup key from the site. Your Cardputer uses it to generate the short codes you’ll enter when you sign in.
3. Match the site’s settings. Most codes have six digits and change every 30 seconds. Choose **Preview code** and enter the current code on the site. Finish with **Done** and **Save entry**.
4. Keep your previous sign-in method until the site accepts the new code. Save its recovery codes separately. If a code keeps failing, `sync the clock`_.

Passwords can store up to 128 entries. Some may live on encrypted pages on your microSD card. If an entry is unavailable, reinsert the original card. Include it in your `backup <Backups and recovery_>`_. To turn off the device passcode, first remove all saved entries.

`↑ Back to guide <guide_>`__

Messages and Phone
------------------

Internet messages and calls use an optional social service. Both people need an account on the same server. You can use the rest of PocketOS without a social account.

Join a server
~~~~~~~~~~~~~

1. Connect in **Settings → Wi-Fi** and check the clock. Open **Phone** or **Messages**. With a LoRa Cap fitted, use **Phone** for internet account settings.
2. For the default MG Labs service, enter your invitation, choose a username and skip to step 4. For another host, press :kbd:`Tab` on the invitation screen, or :kbd:`P` then :kbd:`S` from the main list.
3. Select **Add server**. Type the domain, for example ``social.example.org``, without ``https://`` or a path. Press :kbd:`Enter` to review it and :kbd:`Enter` again to confirm. Enter the invitation and choose a username.
4. Press :kbd:`N` and choose **Add by username** to send a friend request. On the other device, press :kbd:`G0`, open the request and choose **Accept**. The contact appears in Address Book.

.. |join-server| image:: images/join-server.png
   :alt: Choose Add server, enter social.example.org without a scheme or path, then check the domain before switching.

|join-server|

PocketOS remembers MG Labs and up to three custom services. One is active at a time. Each has a separate identity, contact list and history. To switch, highlight a server and press :kbd:`Enter` twice. The filled circle marks the active server.

Use **Add server** for a new service. Use **Edit** only when the same operator moves to a new domain. Editing keeps your existing identity. Removing a profile discards the local sign-in and leaves the account on the server.

**Check who you’re talking to.** A fingerprint is a string of characters that identifies an account’s keys. Press :kbd:`P` from the main list to see yours. On your friend’s device, press :kbd:`N`, highlight your name and press :kbd:`P`. Compare the entire string in person or over another channel you trust. Switch roles to check theirs.

Message or call a friend
~~~~~~~~~~~~~~~~~~~~~~~~

Open your friend’s card in **Address Book**. Press :kbd:`M` to write a message or :kbd:`C` to call.

.. |friend-actions| image:: images/friend-actions.png
   :alt: In Address Book, M opens a message thread with the selected friend and C starts a call.

|friend-actions|

- **Voice note.** With a microSD card inserted, open a conversation in **Messages**. Move left from the start of the input to select the microphone. Press :kbd:`Enter` to record and again to stop. Press :kbd:`P` to preview, :kbd:`Enter` to send or :kbd:`Esc` to discard.
- **Call.** In **Phone**, use :kbd:`←` :kbd:`→` to switch between recent calls and voicemail. During a call, :kbd:`↑` :kbd:`↓` changes volume, :kbd:`M` toggles mute and :kbd:`Esc` ends the call. The original Cardputer and v1.1 use push-to-talk. Hold :kbd:`Space` to talk and release it to listen. ADV also supports hands-free calls.

Phone connects PocketOS accounts over the internet. It cannot dial telephone numbers or emergency services.

`↑ Back to guide <guide_>`__

LoRa messaging
--------------

**Cardputer-ADV · M5Stack Cap LoRa-1262**

Ask the other person which network they use. **MeshCore** and **Meshtastic** both use LoRa, but they can’t read each other’s messages. Choose the same network on both radios. You can send short texts without a phone, Wi-Fi, Bluetooth or a social account.

Other nodes on the mesh can forward a message beyond the range of your own radio. PocketOS listens to one network at a time. It doesn’t act as a repeater or send radio messages to the internet.

**Attach the antenna before connecting or powering the Cap.** Switch off the Cardputer and unplug USB before changing accessories. The Cap and an external screen share the 14-pin EXT connector. Fit one at a time. See the `M5Stack Cap instructions <https://docs.m5stack.com/en/cap/Cap_LoRa-1262>`_.

Send your first radio message
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

1. Attach the Cap with the power off. Start the ADV and unlock it. PocketOS checks the connector after storage starts. PocketOS detects the Cap automatically, even if you’ve saved a display profile.
2. Open **Messages**. Choose **MeshCore** or **Meshtastic** to match the other radios. Choose a region or preset allowed where you are. Check the suggested region, especially when travelling.
3. Press :kbd:`P` on the list to set your radio name. Each network keeps its own identity and settings.
4. Open the first channel with :kbd:`Enter`. Type a short greeting and press :kbd:`Enter`. Review the public-channel prompt and confirm. Anyone listening on that channel may read it.
5. Ask a nearby user on the same network to reply. Use :kbd:`↑` :kbd:`↓` to read history. :kbd:`Esc` returns to the latest message, then to the list.

.. |first-radio| image:: images/first-radio.png
   :alt: Open Messages, select the same network as the other radio, then open a channel. Check the public channel prompt before sending.

|first-radio|

MeshCore
~~~~~~~~

Press :kbd:`R` to select the local preset. Match the preset and frequency used by the group. If PocketOS asks for the time on your first send, enter the local date and time, return to the draft and send it again.

On **Channels**, press :kbd:`N` to join a conversation.

.. |meshcore| image:: images/meshcore.png
   :alt: MeshCore example. On Channels, press N, enter #news, then press Enter. Select the topic on the list to open it.

|meshcore|

- **Hashtag channel.** Keep the leading ``#`` and type the topic. People who know the same hashtag can read it. Treat it as public.
- **Keyed group.** Remove the ``#``, enter the group label and supply the owner's 16-byte key as 24 Base64 characters or 32 hexadecimal digits.

Meshtastic
~~~~~~~~~~

Start with the suggested preset and **Auto** slot if your group uses the defaults. If you can’t hear one another, press :kbd:`R` on the list and compare these settings on both radios.

.. |meshtastic| image:: images/meshtastic.png
   :alt: Press R. Compare region, modem preset, actual frequency slot and primary channel. The US settings shown are an example.

|meshtastic|

- **Region** and **Preset** should match.
- **Frequency slot** sets the frequency within that region. If the group uses a specific slot, select it. :kbd:`←` :kbd:`→` moves one slot and :kbd:`↑` :kbd:`↓` moves ten.
- **Primary** selects the channel used for discovery. With **Auto**, changing it can change the frequency for every channel.

On **Channels**, press :kbd:`N`. Enter the exact channel name (up to 11 characters), the group's Base64 key (24 or 44 characters) and the mode the group uses, **Standard** or **AES-CCM**. The channel starts as a secondary.

If your group uses it for discovery, press :kbd:`R`, choose **Primary**, select the channel and press :kbd:`Enter`. Check the frequency slot again after changing the primary channel. Treat the default shared channel as public.

Direct messages and delivery
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. |mesh-direct| image:: images/mesh-direct.png
   :alt: From Direct, press A to exchange details. MeshCore calls it Advertise. Meshtastic calls it Discover.

|mesh-direct|

1. Press :kbd:`Tab` or :kbd:`←` :kbd:`→` on the list to switch from **Channels** to **Direct**.
2. Press :kbd:`A` to share your name and public key. If the list is empty, :kbd:`Enter` also works. Look for **Advertise** on MeshCore or **Discover** on Meshtastic. Have the other person do the same after you. Meshtastic needs their public key before you can send.
3. Highlight the contact. Press :kbd:`I` and compare fingerprints in person. Anyone can pick a familiar name.
4. Press :kbd:`Enter` to open the conversation. Type your message and press :kbd:`Enter` to send it.

.. |delivery| image:: images/delivery.png
   :alt: Sent means transmission finished. Delivered means a matching receipt came back. Unconfirmed means the send itself could not be verified.

|delivery|

**Sent** means your radio finished transmitting. **Delivered** means a matching receipt came back. Your friend may still be away from the keyboard. If you see **Unconfirmed**, PocketOS couldn’t verify the send itself. Check with your friend before repeating an important message.

**Keep Messages open to listen.** The screen may turn off and lock while the processor stays awake. This uses more power than standby. Internet calls appear as missed during a listening session. Return to the network picker or leave Messages to stop reception.

Radio limits and troubleshooting
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Each network saves up to six channels including the default, 20 contacts and the latest 19 messages plus a draft per conversation. Save anything important before older messages roll off the list.

If the channel stays quiet, try two radios nearby. Check the network, region, preset and channel. On Meshtastic, compare the actual frequency slot too.

Software tests cover message handling. Range and compatibility with other radios still need field testing.

`↑ Back to guide <guide_>`__

External displays
-----------------

**Cardputer-ADV · 320 × 240 SPI panels**

Use the 14-pin EXT connector for one accessory at a time. A detected LoRa Cap takes priority over the display. Power off and unplug USB before swapping them.

PocketOS draws the normal 240 × 135 screen once. The mirror scales completed strips of pixels for the external display. Apps keep their native resolution and the keyboard still controls the interface. Transfers share the SPI bus with microSD, so the external picture can lag during heavy card activity. The EXT connector does not provide HDMI or USB video.

Choose a profile
~~~~~~~~~~~~~~~~

1. Switch off the ADV, unplug USB and remove any other EXT accessory. Connect the display, power on and unlock.
2. Open **Settings → Appearance → External Display** just above **Typeface**. If the display is already active, open **Profile**.
3. Choose the matching profile with :kbd:`←` :kbd:`→`. Press :kbd:`Enter` to save or :kbd:`Esc` to cancel. Restart after changing profiles.
4. Return to **External Display** to adjust orientation, image size and speed. The bootloader, installer and USB recovery screens use the built-in display.

.. |profile-choice| image:: images/profile-choice.png
   :alt: In Appearance, select External Display. Choose the profile with the arrow keys, press Enter and restart. Cap TFT V2 / 2.8 is shown.

|profile-choice|

Start with **Automatic** if your display has the wired XPT2046 chip described below. For a manual profile, check the build and controller together. There are two versions of TERM512.

**Which profile should I use?**

* **Cap TFT V2 / 2.8** for the ILI9341 versions of `Cap TFT V2 <https://github.com/Prokuon/CardputerADV_Cap_TFT_V2>`__, `Cap TFT-2.8 <https://github.com/Prokuon/CardputerADV_Cap_TFT-2.8>`__ and `TERM512 <https://github.com/Prokuon/term512>`__.
* **TERM512** for the `ST7789 version of TERM512 <https://github.com/Big-Jake44/cardputer-adv-external-screen>`__.
* **DIY ILI9341** for this `2.4-inch ILI9341 build <https://github.com/guicmg/cardputer_adv_external_screen>`__.
* **Waveshare 2 in** for this `2-inch ST7789V build <https://github.com/dbgoodPQ/SquaschWatch_CardputerAdv_ST7789V>`__.

**These profiles were tested in simulation.** Physical panels, wiring revisions and timing still need testing on hardware.

Adjust the picture
~~~~~~~~~~~~~~~~~~

.. |screen-sizes| image:: images/screen-sizes.png
   :alt: The same Marble frame mirrored three ways. Full fills 320 × 240 and stretches the ball. Fit keeps it round at 320 × 180. Native centers 240 × 135.

|screen-sizes|

**Fit** keeps the marble round at 320 × 180. Choose **Full** to fill all 320 × 240 pixels with a taller image, or **Native** for the original 240 × 135 picture in the center.

- If the picture is upside down, set **Orientation** to **Flipped**.
- **Mirror** keeps both screens visible. **Built-in** uses only the device screen. With Automatic, **External** lasts until restart. The manual profiles keep the built-in screen available.
- For **Brightness**, Automatic and Waveshare can follow the built-in screen or use a fixed level.
- Automatic starts at 40 MHz and manual profiles at 20 MHz. If the image breaks up, try **20 MHz** and check the wiring with power disconnected. A fixed backlight can remain lit when the image is blank.

**Switching accessories.** Each display profile remembers its settings. PocketOS uses your saved profile again when you switch back from LoRa. Select **Automatic** before leaving the connector empty or fitting an unrelated accessory. A manual profile can continue sending display data with no panel attached. Always power down and unplug USB before swapping.

Play Marble on a larger screen
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

With **Fit** selected, open **Games → Marble → Adventure**. On the course preview press :kbd:`K` for keyboard steering. Leave the display on the desk, use the arrow keys to roll and press the opposite direction to slow down.

For tilt steering, rest the device at a comfortable angle and press :kbd:`Enter` at **Set your grip**. Hold still until the ring fills. Lower an edge to roll toward it and tip back to brake. Press :kbd:`Space`, then :kbd:`Enter`, to recalibrate.

Wiring and automatic detection
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. |display-wiring| image:: images/display-wiring.png
   :alt: All profiles use CS G5, MOSI G14 and clock G40. Cap, TERM512 and Waveshare use DC G6 and reset G3. Automatic and DIY use DC G15 and reset G13.

|display-wiring|

The controller name alone doesn’t tell PocketOS which pins to use. A write-only panel can’t report its wiring. **Automatic** looks for the XPT2046 touch controller using G6 for chip select and G39 for data out. PocketOS uses that chip for detection only. You still use the keyboard.

* **DC G15, reset G13.** Automatic uses backlight G3. Under **Controller**, choose ILI9341 or ST7789V. The DIY ILI9341 profile uses a fixed backlight and needs no XPT2046.
* **DC G6, reset G3.** Cap TFT V2 / 2.8 and TERM512 have fixed backlights. Waveshare 2 in uses G4 for the backlight.

All profiles share G5 for chip select, G14 for MOSI and G40 for the clock. The G numbers identify GPIO pins.

Consult the `ADV pin table <https://docs.m5stack.com/en/core/Cardputer-Adv>`_ and the exact module's electrical specifications before wiring. Use 3.3 V logic and a suitable backlight driver. Leave the TFT data output (SDO) disconnected from the shared microSD bus.

If the microSD card stops working with a display attached, switch off, unplug USB and disconnect the display. Check the card again before changing any files.

`↑ Back to guide <guide_>`__

Backups and recovery
--------------------

A full backup saves the internal 8 MiB of flash, including account keys and settings. Keep the microSD card in the device. **Core + microSD** also saves files PocketOS manages on the card, excluding swap space. Copy unrelated files separately.

.. |backup| image:: images/backup.png
   :alt: A full backup combines an 8 MiB flash image and, with Core + microSD, managed files from the card. Download an encrypted .pocket file.

|backup|

Save a copy on your computer
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

1. In the `web installer <https://mglabs.dev/pocket>`__, choose **Backups → Full backup → Back up only**.
2. With the power switch off, hold :kbd:`G0` while plugging in USB-C when the browser asks for a device. Release :kbd:`G0` and connect.
3. If you have card files, check that the saved backup says **Full + microSD**. If the card is missing from the backup, stop here and check it before erasing anything.
4. Choose **Download** to save an encrypted ``.pocket`` file. Clearing browser data can remove the browser’s copy. Store the password separately. The installer cannot recover it for you.

Restore a backup
~~~~~~~~~~~~~~~~

Open **Backups** in the same browser profile, or choose **Import backup** and unlock a downloaded file with its original password. Importing a file only adds it to the list.

Select your backup and choose **Restore**. A full restore replaces the internal contents, including the firmware, with the saved version. Insert a compatible card with enough space for any saved card files. Select **Back up & restore** and use the same power and :kbd:`G0` steps as above. Wait for verification before unplugging. You’ll need the device passcode that was in use when you made the backup.

If you’re moving to a replacement Cardputer, keep the original offline. Both devices would otherwise have the same account keys. Restoring a backup won’t revoke a lost device’s keys.

Update through Settings
~~~~~~~~~~~~~~~~~~~~~~~

When an update is available, use **Update** in the `web installer <https://mglabs.dev/pocket>`__ to keep your files and settings. **Install** replaces the internal contents.

1. Leave the Cardputer **on** with :kbd:`G0` released. Open **Settings → Updates** and wait for the device to restart into its updater.
2. In the browser, choose **Update**. Keep **Core + microSD** selected to include managed card files. Click **Connect & update**.
3. Plug in USB-C when the picker opens. Select your Cardputer and click **Connect**. Keep it connected through backup, verification, restart and clock sync.

Factory reset
~~~~~~~~~~~~~

**A factory reset keeps PocketOS and your registered Messages and Phone identity.** If a passcode protects that identity, you’ll still need it. If you’re giving the device to someone else, remove your microSD card and use a clean **Install** after making a backup. A clean install removes the local account keys. Neither operation deletes the account on the server.

.. |reset| image:: images/reset.png
   :alt: RESET clears local settings and data but keeps the registered social identity. FORMAT erases the entire microSD card. Check the confirmation carefully.

|reset|

A factory reset clears saved logins, settings, Wi-Fi credentials, pairings, alarms, calendar entries and internal files. On a mounted card it also clears the **Home**, **Private**, **Voice**, **Data**, **apps** and **Swap** folders under ``/Pocket/``. Removing the card protects its files from deletion, but you can still lose access to encrypted data when the device resets.

1. Download and check your backup. To keep the card out of the reset, turn off the Cardputer and remove it before starting.
2. Turn the device on and connect USB-C for steady power. Open **Settings → System**. Use :kbd:`←` :kbd:`→` to select **Storage** and scroll down to **Factory reset**.
3. Press :kbd:`Enter`, type ``RESET`` and press :kbd:`Enter` again. You can cancel with :kbd:`Esc` before the final confirmation. Leave the power connected until the device restarts.

Reconnect to Wi-Fi and leave the Cardputer awake. For each approved contact whose fingerprint you kept, the service can return up to 100 retained items. Audio downloads when you open it with a microSD card inserted. The server can’t restore unsent drafts, your call log, local contact edits or saved passwords.

Format a microSD card
~~~~~~~~~~~~~~~~~~~~~

**Formatting erases every file on the card, including files unrelated to PocketOS.** Copy anything you need to another device first. With a mounted FAT32 card and USB power connected, open **Settings → System → Storage → Format microSD**. Press :kbd:`Enter`, type ``FORMAT`` and press :kbd:`Enter` to confirm. Leave the card in place through the restart.

`↑ Back to guide <guide_>`__

Security and privacy
--------------------

Your device passcode protects the key PocketOS uses to open your private data. The backup password protects copies you keep elsewhere. The person who runs your social server needs neither one.

What stays on the device
~~~~~~~~~~~~~~~~~~~~~~~~

PocketOS creates a vault key during setup. It protects your notes, account keys, saved logins and message history. **Private files stay encrypted when PocketOS saves them to microSD.** PocketOS encrypts both filenames and contents in its private storage. Ordinary files you copy directly to the card can still be read on another computer.

Set a `device passcode <Set a passcode_>`__ to protect the vault key. If you skip that step, the device can unlock the vault on its own.

After you unlock the device, the key can stay in memory so background services can run. The screen can lock ten minutes after it goes dark, even while the processor is awake. Switching the device off makes it ask for the passcode again at startup.

End-to-end encryption
~~~~~~~~~~~~~~~~~~~~~

**The social server can’t read your messages, play your voice notes or voicemail, or listen to your calls.** Messages and Phone use end-to-end encryption. Your Cardputer encrypts each message or audio frame before sending it. Your friend’s Cardputer verifies and decrypts it. The two devices derive the keys locally, so the server never gets the secret it needs to turn the data back into text or sound.

This works the same way on MG Labs and on a server you host yourself. With verified contacts, even someone with full access to the server and its database can’t decrypt the conversation from what the server holds.

.. |encryption| image:: images/encryption.png
   :alt: The sender encrypts the message on the Cardputer. The social server holds the encrypted message. The recipient verifies and decrypts it. The server can see the routing information.

|encryption|

**How can you send a message to someone who’s offline?** Their Cardputer publishes a signed public key for incoming messages. Your device verifies the signature and uses that key to protect the message. The server can store and deliver it. The public key alone can’t open it. That takes the matching private key in your friend’s vault.

**On a live call**, the two Cardputers authenticate each other and establish fresh keys before sending audio. Your Cardputer encrypts sound from the microphone. The server relays those encrypted frames to your friend’s device for playback. Both devices discard the call keys at hangup or disconnect.

**Verify the first exchange.** PocketOS remembers each contact’s first public keys and rejects a different pair. Compare the full fingerprints in person or over another trusted channel to confirm those keys belong to you and your friend. Follow the steps in `Join a server`_ and check again if either fingerprint changes.

**Public LoRa channels work differently.** Anyone listening on the channel can read the messages.

What the server sees
~~~~~~~~~~~~~~~~~~~~

The server knows **who is communicating and when**. It can see usernames, public keys, contact relationships, IP addresses, message sizes and delivery status. Typing indicators are temporary. Your draft stays on your Cardputer.

The service records the last address used and keeps activity totals by account, address and action for 30 days. The messages and recordings it holds for delivery remain encrypted.

**Installation count.** About once an hour, an awake device that’s already online can report a random installation identifier to MG Labs, even without a social account. The report doesn’t include the hardware serial number, username or message content. Choosing a custom social server pauses these reports. PocketOS won’t wake up or turn on Wi-Fi just to report.

How the keys work
~~~~~~~~~~~~~~~~~

**TLS** protects each device’s connection to the server. **End-to-end encryption** protects the conversation between the two devices. Even after the server removes the TLS layer, the message or audio inside is still encrypted.

* **Identity.** Each Cardputer creates two P-256 key pairs, one for signatures and one for key agreement. The fingerprint covers both public keys. The private keys stay in the device vault.
* **Messages and recordings.** For each text, voice note or voicemail, the sender generates a fresh P-256 key pair. The devices use ECDH and HKDF-SHA256 to derive a key for that message. AES-256-GCM encrypts the content and lets the receiver reject altered data.
* **Calls.** Each call uses a fresh authenticated P-256 exchange. Audio travels under a different key in each direction. Each direction changes its key every 1,500 audio frames.
* **History.** Each device encrypts its own recovery keys with a secret derived from its vault. The server can return those encrypted keys with saved messages, but it can’t unlock them. A full device backup can restore that access, so protect it as carefully as the Cardputer. Live call keys stay out of the archive.

`↑ Back to guide <guide_>`__

Inside PocketOS
---------------

When you type a letter in Notes, the keyboard driver sends a key event to the active app. Notes updates the text. PocketOS prepares the new frame and the display worker redraws the changed areas. While those pixels travel to the screen, the app can handle your next key press.

.. |keystroke| image:: images/keystroke.png
   :alt: A keyboard event passes through Pocket.cpp to Notes.cpp. Paint.cpp and Screen.cpp prepare and draw the changed parts of the screen.

|keystroke|

To follow that path in the source, start at ``os/src/Pocket.cpp``, then read ``Sessions.inc``, ``Paint.cpp`` and ``Screen.cpp``.

CPU scheduling
~~~~~~~~~~~~~~

**MG Labs built PocketScheduler, the custom dual-core workload scheduler for PocketOS.** It decides which jobs to start, how much work fits before the next frame and when background tasks should yield to input, rendering or audio.

MG Labs integrated PocketScheduler with Espressif’s modified FreeRTOS kernel for the ESP32-S3. The kernel handles preemption and timers. PocketOS uses custom hooks to measure load on both cores without adding a periodic wakeup. It uses those measurements to adjust foreground priority, divide rendering work and pace storage and network traffic.

.. |cpu| image:: images/cpu.png
   :alt: MG Labs’ PocketScheduler coordinates both cores. Core 1 handles input, apps, storage and live voice. Core 0 handles display output and internet transport. ESP-IDF FreeRTOS handles preemption and timers.

|cpu|

**While you play Marble**, PocketScheduler measures how long each frame takes to prepare and display. It uses recent timings to predict whether a storage job will fit before the next frame. If a card write runs long, it reduces the next round of background work and gives overdue jobs priority.

When an audio buffer runs low, other workers back off to give playback time to recover. When Core 0 is busy drawing and Core 1 has time to spare, Core 1 can render a strip of the same frame in parallel. Core 0 can finish that strip itself if the result arrives too late.

The usual split is easiest to see in ``os/src/``.

* **Core 1** handles input and apps in ``Pocket.cpp``, storage and paging in ``Storage.cpp`` and ``Native.inc``, and live voice.
* **Core 0** transfers pixels in ``Screen.cpp`` and handles internet transport in ``Net50.cpp``.
* **Shared work.** ``os/include/StripAssist.h`` manages the handoff between the two rendering cores. The recording worker in ``Voice50.cpp`` chooses a core at startup based on load.

See ``os/include/PocketScheduler.h`` for the scheduling policy and ``os/src/PocketLoad.cpp`` for the kernel hooks.

Memory and applications
~~~~~~~~~~~~~~~~~~~~~~~

**The Cardputer’s 8 MiB of internal flash is only part of your storage.** Insert a writable FAT32 microSD card and PocketOS automatically uses it for both encrypted file overflow and encrypted virtual memory. You can use one feature without triggering the other.

**Automatic file overflow.** If saving a new note would leave less than 10% of the internal file volume free, PocketOS saves it to microSD automatically. Both the name and contents stay encrypted with AES-256-GCM. Notes shows files from both locations in one library. Edits go back to the original location. New game records can overflow to the card too.

**Encrypted virtual memory.** Leave an edit open in Nano and switch to a game. If RAM gets tight, PocketOS can move inactive app data to the card in 4 KiB pages, even with plenty of free space on internal flash. It verifies the write before releasing the RAM. When you return, PocketOS checks and decrypts the pages to restore your text, cursor and selection.

PocketOS protects these temporary pages with AES-256-GCM and a fresh key held in RAM for that boot. Save your work before restarting. The key disappears at shutdown.

**Pocket VM** supports an 8 GiB virtual address space. It allocates space on the card only as pages change. Actual capacity depends on free card space. Live task stacks and hardware buffers still need physical RAM. PocketOS also renders the screen in narrow strips to keep memory use down.

Open **Settings → System → Storage** to check both drives. Under **Settings → System → Memory**, look at **Native apps** and **Page activity** to see how much app data has moved out of RAM and how often PocketOS has restored it.

**Internal flash layout.** This diagram covers the built-in 8 MiB only. Your microSD card adds storage beyond it.

.. |flash| image:: images/flash.png
   :alt: 8 MiB flash in address order. Boot and metadata 64 KiB, PocketOS 7,092 KiB, internal files 652 KiB, USB updater 320 KiB and settings 64 KiB.

|flash|

.. raw:: html

   <details><summary><strong>Find an app in the source code</strong></summary>

Follow a feature from the interface to its implementation in ``os/src/``.

* **Home, search and settings**  ``Launcher.inc``, ``QuickFind.inc``, ``Preferences.inc``
* **Notes, calendar and reminders**  ``Notes.cpp``, ``Planner.inc``
* **Calculator, astronomy and Signal Lab**  ``Calculator.cpp``, ``Astronomy.inc``, ``SignalLab.inc``
* **Music, recording and audio tools**  ``PocketMusic.inc``, ``Memos.inc``, ``Studio.cpp``, ``Tune.cpp``, ``SoundLab.inc``
* **Passwords, storage and USB Drive**  ``Passwords.inc``, ``Vault50.cpp``, ``USBDrive.inc``
* **Messages, Phone and LoRa**  ``Comm50.inc``, ``Voice50.cpp``, ``RadioChat914.inc``
* **Terminal and Pocket VM**  ``PShell.cpp``, ``Virtual.cpp``
* **Bricks, Tetroid, Miso, Pip, Nimori and Marble**  ``Prism.cpp``, ``Flux.cpp``, ``Miso.cpp``, ``Pip.cpp``, ``Nimori.cpp``, ``Marble.cpp``

.. raw:: html

   </details>

What runs during standby
~~~~~~~~~~~~~~~~~~~~~~~~

In ordinary standby the ESP32-S3 enters light sleep. The two main cores pause and RAM keeps your app state. PocketOS checks for unfinished writes and arms the next alarm or scheduled task before sleeping. The original Cardputer and v1.1 use the low-power coprocessor to scan the keyboard. The ADV uses a keyboard interrupt.

See ``os/src/Standby.inc`` for the sleep decision, ``os/src/ULP.cpp`` for the handoff and ``os/ulp/`` for the code that runs on the low-power processor.

`↑ Back to guide <guide_>`__

How the backend works
---------------------

The optional social service runs in one Python module, ``service/cardputer.py``. People on the same server can find each other by username, approve a contact request, exchange messages and make calls. Each server has its own accounts and invitations.

.. |backend| image:: images/backend.png
   :alt: SQLite holds encrypted messages, voice notes and voicemail for delivery. The server relays encrypted live audio in memory without the call keys.

|backend|

1. **Registration.** The operator sets an invitation code in the admin console. When someone joins, the service registers their username and public keys. Their private keys stay on the device.
2. **Sign-in.** The server sends a fresh challenge. The device signs it to prove it owns the account. The server checks the signature before opening a session.
3. **Delivery.** The service checks that both people have approved the connection. It saves encrypted messages in SQLite and queues updates for the recipient. A connected device receives events over a WebSocket. An offline device catches up when it reconnects.
4. **Calls.** The service handles ringing and relays encrypted audio in memory. The two Cardputers hold the call keys. The service saves encrypted voice notes and voicemail for later delivery and keeps live call audio out of the database.

Only one live connection and one call can be active per account. The server keeps up to 100 messages per pair of contacts, including recordings. A recording can last up to 60 seconds. Keep a separate copy of anything you need to retain.

Self-host the backend
---------------------

The server needs just ``service/cardputer.py`` from this repository. It creates its own SQLite database and includes the administration page. Users can join your service from their Cardputers without an MG Labs account or a firmware rebuild.

This guide assumes you already run a Linux web server and know how to manage DNS, Nginx and HTTPS. You’ll need a domain that resolves over IPv4 and a trusted certificate, for example from Let’s Encrypt. The steps below use Python 3.12 and Gunicorn on the same machine as Nginx.

1. Configure your domain and private storage
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Copy ``cardputer.py`` into a private, persistent directory owned by a dedicated service account. In that copy, change the existing ``HOST`` constant to your lowercase DNS name.

.. code-block:: python

   HOST = "social.example.org"

Use the bare hostname, without a scheme, port or path. The device accepts up to 127 ASCII characters, with up to 63 between dots. Use the same hostname in DNS, the certificate, Nginx and the device profile.

On first use the service creates ``.cardputer-private/pocket.sqlite`` beside the module. Give the service account write access there. Keep that directory outside the web root and out of version control. Preserve it across deployments.

2. Load the admin password and start Python
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

From the directory containing ``cardputer.py``, prepare a virtual environment.

.. code-block:: sh

   python3 -m venv .venv
   .venv/bin/python -m pip install Flask Flask-WTF gunicorn 'websockets>=15,<17' 'cryptography>=41'

Create a private ``.env`` file readable only by the service account. Set ``CARDPUTER_ADMIN_PASSWORD`` to a long, unique random password. Use 24 to 1,024 UTF-8 bytes with no spaces at either end. Replace the placeholder below. The server won’t accept the example value.

.. code-block:: text

   CARDPUTER_ADMIN_PASSWORD='REPLACE_WITH_YOUR_PRIVATE_RANDOM_PASSWORD'

**Creating the file alone won’t set the password.** The server reads the process environment. Have your service manager load ``.env`` before starting Gunicorn. For a manual launch, use the commands below only with a trusted, shell-compatible file you wrote yourself.

.. code-block:: sh

   chmod 600 .env
   set -a
   . ./.env
   set +a
   .venv/bin/gunicorn --bind 127.0.0.1:37865 --workers 1 --threads 4 'cardputer:create_app()'

Run the same Gunicorn command under your service manager for normal operation. The WebSocket listener starts when the first device signs in. Only the HTTPS proxy needs to be publicly reachable.

3. Route HTTPS and WebSocket traffic
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. |routes| image:: images/routes.png
   :alt: Nginx listens on HTTPS port 443. Only /cardputer/live goes to the WebSocket listener on 127.0.0.1:37866. Admin, count and other device requests go to Gunicorn on 127.0.0.1:37865.

|routes|

Serve the full certificate chain on port **443**. Forward requests to the loopback address ``127.0.0.1`` using the routing shown above. Preserve the path and host. Have Nginx set ``X-Real-IP`` from the trusted client address and ``X-Forwarded-Proto`` to ``https``. Replace untrusted forwarding headers at the proxy. Disable caching for the service and keep sensitive request data out of logs.

* ``/cardputer/live`` goes to **37866**. Allow a WebSocket GET with HTTP/1.1 upgrade and connection headers. Disable buffering and allow long connections.
* ``/cardputer/admin`` goes to **37865**. Allow browser GET and POST. Preserve origin checks and the ``pocket_admin`` and ``pocket_form`` cookies.
* ``/cardputer/count`` goes to **37865**. This is a rate limited 17-byte binary POST. Exclude query strings, cookies, credentials and browser origins.
* Other paths under ``/cardputer/`` go to **37865**. Allow binary POST requests, preserve device authorization and strip browser cookies.

Give the three exact paths their own Nginx locations. A POST-only rule across the whole prefix would block both the admin page and live calls. Test the configuration with ``nginx -t`` before reloading Nginx.

4. Sign in and invite users
~~~~~~~~~~~~~~~~~~~~~~~~~~~

1. Visit ``https://social.example.org/cardputer/admin`` on your domain, with no trailing slash. Sign in as ``admin`` with the password from your environment.
2. Choose **Set invite code**. Enter the new code twice, confirm with the admin password and keep a private copy. New enrollment stays closed until you do this.
3. Share the domain and invitation with users. Keep the admin password private. The console lets you manage invitations, review activity and administer accounts.
4. Follow `Join a server`_ on two devices. Accept a friend request, compare fingerprints, exchange messages both ways and try a call.

.. raw:: html

   <details><summary><strong>Troubleshooting and backups</strong></summary>

- **Admin page returns 503.** Check that the running process received a valid password from the environment.
- **A device can’t join.** Check the clock, invitation, certificate chain, domain and proxy headers.
- **Sign-in works but calls fail.** Check the WebSocket upgrade and the exact path on port 37866. Check that Nginx allows long-lived connections.

Before replacing the service, stop it and make a consistent backup of ``.cardputer-private/``. Keep it private and restore it alongside the module when moving hosts.

.. raw:: html

   </details>

`↑ Back to guide <guide_>`__

Repository guide
----------------

.. |source-map| image:: images/source-map.png
   :alt: The os directory contains the device software. The service directory contains cardputer.py, which runs on the host and includes the admin console.

|source-map|

Start in ``os/src/`` for the system and apps. Device interfaces and embedded resources also live in ``os/include/``.

* ``os/ulp/`` contains the programs that run on the low-power coprocessor. ``os/updater/`` contains the resident USB updater.
* ``os/transport/`` contains network and certificate code. ``os/vaultKdf/`` handles vault key derivation.
* ``os/third_party/`` includes the libraries and local changes for SD, low-power memory allocation and Bluetooth.
* ``os/partitions.csv`` defines the flash layout. The social service lives separately in ``service/cardputer.py``.

The firmware targets Arduino-ESP32 2.0.17 and ESP-IDF 4.4.7. A build also needs the matching toolchain, SDKs, build options and the compiled program for the low-power coprocessor. The `official installer <https://mglabs.dev/pocket>`_ contains the ready-to-use firmware.

License
-------

Original PocketOS material is source-available for noncommercial use. You may study, modify, fork and redistribute it at no charge under the license. Keep the notices, identify your changes and distinguish your versions from official MG Labs releases.

Commercial use requires prior written permission from the applicable rights holders. This includes selling a product bundled with PocketOS, even if the software is listed as free. Third-party components retain their own terms. See ``LICENSE`` for the complete conditions and notices.

`↑ Back to guide <guide_>`__
