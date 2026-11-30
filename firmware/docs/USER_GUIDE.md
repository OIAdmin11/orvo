# Orvo user guide: setup and settings

Everything about Orvo is set up on its touch screen. You need a 2.4 or 5 GHz Wi-Fi network and,
for the voice assistant, a Home Assistant server on the same network.

Pictures of every screen are in [`docs/screens/`](screens/).

## First-time setup

Orvo runs the setup wizard the first time it starts and after a factory reset. Tap **Next** (or
swipe left) to move on and **Back** (or swipe right) to go back.

1. **Welcome** ([20](screens/20-setup-welcome.png)). Tap **Get started**.
2. **Language** ([21](screens/21-setup-language.png)). English for now; more languages will come
   in later updates.
3. **Wi-Fi** ([22](screens/22-setup-wifi.png)). Orvo lists the networks it can hear, strongest
   first. Tap yours, type the password on the on-screen keyboard
   ([22b](screens/22b-setup-wifi-password.png)) and tap **Join**. Tap the eye to show the
   password, **?123** for digits and symbols, the arrow for capitals. For a hidden network, tap
   **Other network...** at the end of the list and type its name first. If joining fails, Orvo says
   why (for example a wrong password) and lets you try again. When it is online you will see
   **Connected!** ([22c](screens/22c-setup-wifi-connected.png)). You can **Skip** this step and set up
   Wi-Fi later in Settings.
4. **Time zone** ([23](screens/23-setup-time-zone.png)). Pick your zone (Central Time is the
   default) and 12- or 24-hour time. The time itself comes from the internet.
5. **Home Assistant** ([24](screens/24-setup-home-assistant.png)). Orvo shows its address and port
   **10700** in big type. In Home Assistant:
   * Go to **Settings > Devices & services**. Orvo usually appears under **Discovered** as
     *Wyoming Protocol*; tap **Configure**.
   * If not, tap **Add integration**, choose **Wyoming Protocol**, and type the host and port shown
     on Orvo's screen.
   * Then pick the voice assistant (Assist pipeline) Orvo should use.
   Orvo notices when Home Assistant connects and moves on by itself
   ([24b](screens/24b-setup-home-assistant-paired.png)). You can **Skip** and pair later.
6. **Privacy** ([25](screens/25-setup-privacy.png)). What Orvo's microphone does and what is sent
   where. Tap **I agree** to continue.
7. **Done** ([26](screens/26-setup-done.png)). A few tips, then **Start using Orvo**.

## Getting around

* Swipe left and right to move between Orvo's screens: face, photos, calendar, Now Playing and
  **Settings**.
* Tap the face to see Orvo react. With the wake word turned off, tapping the face starts listening.
* **Quiet mode**: tap the small speaker button at the bottom left of the face. It turns red with a
  slash ([1c](screens/1c-face-quiet.png)) and Orvo makes no sound at all: no voice, chimes, timer
  beeps, music or stories. He still hears "Hey Orvo" and answers on his face, just silently. On the
  other screens a **Quiet mode** badge shows it ([1d](screens/1d-photos-quiet-badge.png)). Tap the
  button again (or say "Orvo, unmute" / "you can talk again") to hear him again. You can also say
  "Orvo, be quiet".
* Settings closes by itself after a while, or tap the **X** at the top right.

## Timers

Say "Hey Orvo, set a timer for 10 minutes" (or "a pasta timer for 8 minutes"). The countdown shows
at the top left ([8](screens/8-timer-countdown.png)); with more than one, the soonest is shown with
"+1". "How much time is left", "pause the timer", "add 2 minutes" and "cancel the timer" work too.

When it is done, Orvo chimes and shows **Time's up!** ([8b](screens/8b-timer-done.png)). To stop it,
tap **Dismiss**, say "Hey Orvo", or say "Hey Orvo, dismiss the timer". It stops by itself after
5 minutes. In quiet mode the card still shows but there is no chime.

## Weather

Ask "Hey Orvo, what's the weather?", "will it rain tomorrow?" or "what's the forecast?". While Orvo
answers, the screen shows the weather with moving sun, clouds, rain or snow, the temperature, today's
high and low, and the next hours or days ([14](screens/14-weather-sunny.png),
[days](screens/14-weather-week.png)). It goes away a few seconds after he finishes; tap to close it
sooner. It needs the weather package on the smart-home server (see homeassistant/INSTALL.md).

## Settings

Open Settings by swiping to it, or from the quick menu's gear. The icons along the top are the
sections; tap one to switch. Every change is applied right away and remembered after a restart.

### Wi-Fi ([30](screens/30-settings-wifi-tabs.png))
Shows the network Orvo is on, the signal, and its IP address. Tap another network to switch, use
**Other network...** for a hidden one, or **Forget** to remove the saved network (Orvo goes
offline until you pick one again). **Pair** shows the Home Assistant details.

### Sound ([31](screens/31-settings-sound.png))
* **Volume**: how loud Orvo talks, rings timers and plays chimes. Use **-** and **+**.
* **Sound effects**: the little taps and chimes when you touch the screen.
* **Test**: plays a chime at the current volume.
* **Quiet mode**: the same switch as the speaker button on the face (see above).

### Display ([32](screens/32-settings-display.png))
* **Brightness**.
* **Photo slideshow**: show your photos when Orvo is idle, and **Start it after** 1, 5, 15 or 30
  minutes. **Clock on photos** adds the time on top.
* **Screen schedule** ([32b](screens/32b-settings-schedule.png)): show photos, the calendar,
  the face or Now Playing at set times of day. Tap a rule to change it
  ([32c](screens/32c-settings-schedule-edit.png)): what to show, from, until, and which days.
  **Add a time** makes a new one; **Delete** removes it.

### Voice ([33](screens/33-settings-voice.png))
* **Microphone**: turn it off and Orvo stops listening completely. A red **Mic off** badge stays
  in the corner of every screen while it is off ([1b](screens/1b-face-mic-off-badge.png)).
* **Wake word**: with it on, say "Hey Orvo". With it off, Orvo only listens after you tap its face.
* **Time to speak**: how long Orvo waits for you to start talking after the wake word (or a tap).
  **Off** (the default, same timing as before) starts listening right away. **Short** (4 seconds),
  **Normal** (8 seconds) or **Patient** (15 seconds) hold the listen open until you start talking.
* **Privacy mode**: the microphone is off, and Orvo also leaves out what was said from its logs
  and captions. The badge reads **Privacy mode**.
* **What Orvo sends** ([33c](screens/33c-settings-privacy-info.png)): a plain-language summary.
* **Stories** ([33d](screens/33d-settings-voice-stories.png)): now and then, when nobody is using him,
  Orvo tells a short, goofy, kid-friendly story like a playful old buddy (with his normal
  talking face). He knows 40 of them and won't repeat one until he has told them all. **Off**,
  **Rarely** (every 2 to 4 hours), **Sometimes** (about every 45 to 90 minutes) or **Often** (every 15
  to 30 minutes). **Quiet at night** keeps him from doing it from 10 PM to 8 AM. **Tell me one now**
  asks for one right away. You can also say "tell me a story" or "stop rambling". Needs the Home
  Assistant stories package (see homeassistant/INSTALL.md).

### Time ([34](screens/34-settings-time.png))
* **Time zone** ([34b](screens/34b-settings-time-zone.png)) and **24-hour clock**. The time is set from
  the internet automatically.

### Home Assistant ([35](screens/35-settings-home-assistant.png))
Whether Home Assistant is connected, Orvo's host (IP address), port 10700 and network name
(`orvo.local`). **How to pair** repeats the steps above ([35b](screens/35b-settings-pairing.png)).

### About ([36](screens/36-settings-about.png))
Orvo's name, firmware version, IP address and MAC address, where the source code lives, and the
**open-source licenses** of the software inside Orvo ([36b](screens/36b-settings-licenses.png)).

### Factory reset ([37](screens/37-settings-reset.png))
Erases Wi-Fi, all settings and the setup flag, then restarts into the setup wizard. Photos you
uploaded stay. Orvo asks you to confirm first ([37b](screens/37b-settings-reset-confirm.png)).
Home Assistant keeps its Orvo device; after the reset Orvo may get a new IP address, in which case
update it in Home Assistant (or remove and re-add the Wyoming device).

## What Orvo sends, and where

* Orvo's microphone audio goes only to **your** Home Assistant, over your own network. Home
  Assistant listens for the wake word and works out what you asked.
* Nothing goes to Orvo's makers. There is no account and no cloud service of ours. Home Assistant
  may use voice or AI services that you set up there.
* With the microphone off or privacy mode on, Orvo sends silence.

## Updating Orvo

New firmware is published on GitHub as files you flash with a USB cable; see the README
(**Build and flash**). An app-only update keeps your Wi-Fi and settings.
