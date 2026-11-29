# Orvo music (Spotify) and audiobooks (Audible) with Music Assistant

Checked 2026-11-14 against music-assistant.io and the Music Assistant releases page. The current
stable server is **2.10.12** (2.11 is in beta).

## What you need, and what's been verified

| Piece | Status | Requirement |
|---|---|---|
| Music Assistant server | stable 2.10.x, runs as a container with **host networking** | 64-bit CPU, 2 GB+ RAM (a small home server is fine) |
| Spotify provider | supported (artists, albums, tracks, playlists, podcasts) | **Spotify Premium** (Duo/Family OK; free accounts are refused during setup) |
| Spotify playback engine | *librespot* (default, community) or *Spotify Soloist* (official) | librespot "usually will not play" on Premium accounts **created since Dec 2024**. Those accounts need Soloist: a personal API key from Spotify's developer site + a one-off pairing with the Spotify app. MA notes Spotify's terms don't clearly allow Soloist this way ("at your own risk") |
| Audible provider | supported (audiobooks + podcasts, chapters, multiple accounts) | paid Audible account; sign-in by OAuth (copy/paste a URL, below) |
| Audible resume position | **pulls** your Whispersync position (added in 2.10), so a book starts where your phone left off | **pushing** your position back to Audible is unclear: the docs say it syncs both ways, but the same page's *Known issues* still lists "Last playback position is not currently reported back to Audible". MA keeps its own position either way, so Orvo always resumes. Test it once from your phone before you rely on it |
| Audible search | not supported by the provider itself | the scripts here search MA's **library** (Audible titles are synced into it), which works for titles you own |
| Voice in the smart-home server | the built-in intents can only pause / next / volume | starting a playlist / artist / book uses `custom_sentences/en/orvo_music.yaml` + `packages/orvo_music.yaml` (and the scripts are exposed so the conversation agent can use them too) |

Audiobookshelf isn't needed: the Audible provider covers listening, chapters and resume.

## Where the sound comes out

Since firmware **v1.4.0** Orvo is a Music Assistant player itself. It uses **Sendspin**, Music
Assistant's own protocol, through the official ESP-IDF library `sendspin/sendspin-cpp` (0.9.5), with
the player, controller, metadata and artwork roles. So:
- Music and books play through **Orvo's own speaker** (FLAC 48 kHz mono from MA, filtered down to the
  speaker's 16 kHz on the device).
- Orvo advertises itself on the LAN (mDNS `_sendspin._tcp`, port **8928**, path `/sendspin`). MA's
  built-in Sendspin provider then connects **to Orvo** (MA → Orvo:8928).
- In the smart-home server, Orvo appears as a Music Assistant media player, normally
  `media_player.orvo`. The package targets it via the helper `input_text.orvo_music_player`.
  Leave the helper empty to use Orvo, or set it to another MA player (Sonos, Chromecast, ...) to
  play somewhere else.
- When you say "Hey Orvo", the music pauses (or just goes quiet; you choose on Orvo's page). Once
  Orvo has answered it carries on, unless you asked it to pause or stop.
- Orvo's screen gets a **Now Playing** mode with cover art, title/artist (or book/author), progress
  and touch controls.

### Add Orvo as a player in Music Assistant
1. Flash v1.4.0 (see FLASH-v1.4.0.md). Orvo has to be on the same LAN as your server.
2. MA UI → Settings → **Player providers**. Make sure **Sendspin** is enabled (it's built in on
   2.10+). If MA runs with host networking it finds Orvo by itself.
3. MA → Settings → Players. **Orvo** shows up:
   - **Guest access on** (Orvo's default): it works right away. If MA asks, choose *Connect unpaired*.
   - **Guest access off** (Orvo's page → *Music & audiobooks* → switch off "Let your music server
     connect without a code"): choose **Pair device** in MA and paste the linking code from
     Orvo's page (starts with `SP:`).
4. If Orvo isn't found (mDNS blocked between networks), open the Sendspin provider settings and add
   Orvo's IP to **Manual IP addresses for discovery**.
5. Firewall: MA connects *out* to Orvo on TCP 8928, so nothing extra has to be opened on your server for
   that. Orvo's own page shows "playing / paused / ready / waiting".
6. In the smart-home server: Settings → Devices & services → Music Assistant. Find Orvo's player
   entity and give it Orvo's area. If its id isn't `media_player.orvo`, put the real id in the helper
   **Orvo music player** (`input_text.orvo_music_player`) under Settings → Devices & services →
   Helpers.

Sendspin is still labelled a *technical preview* in Music Assistant. If a MA update breaks
playback, Orvo's voice and screen are unaffected, and you can point the helper at another speaker
in the meantime.

## 0. Easiest: play from your phone (no API keys, no server sign-ins)

Recommended for Spotify. Music Assistant's **Spotify Connect** plugin (go-librespot engine) makes
**Orvo** appear in the Spotify app's device list. You play on the phone; Music Assistant streams to
Orvo over Wi-Fi.

What's needed: Spotify **Premium** on the phone (go-librespot needs no API key, but it's meant for
Premium accounts created before Dec 2024; newer accounts may need the Soloist engine, which needs
a personal API key). The phone must be on the home Wi-Fi.

On the phone:
1. Join the home Wi-Fi (not mobile data or a guest network).
2. Open Spotify and start any song.
3. Tap the **speaker/devices icon** at the bottom of the player and pick **Orvo**.
4. Orvo plays it, and its screen shows Now Playing (cover, title, controls).

Controls: the Spotify app, Orvo's touch screen (play/pause/skip/volume), or "Hey Orvo, pause".
Saying "Hey Orvo" pauses the music; Orvo carries on after answering unless you said pause/stop.

How it was set up on your server (already done, 2026-11-15): the `spotify_connect` and
`ariacast_receiver` plugins were added to Music Assistant's `settings.json` (connected player =
Orvo, advertised name = player name only, so the phone shows just "Orvo"). The original is at
`~/music-assistant/data/settings.json.pre-orvo-plugins`. In the MA UI it's Settings → Plugins →
Spotify Connect.

### Other Android apps (optional): AriaCast
The **AriaCast Receiver** plugin is also on, announcing itself as **Orvo**. Install the AriaCast
app (APK from github.com/AriaCast/AriaCast-app; it's not on Google Play), open it, tap **Orvo**,
allow "record/cast audio", then play something. It captures the phone's audio, so it works only
with apps that allow capture (local players, many podcast apps, YouTube in a browser...).

### Audible from the phone: not possible over Wi-Fi
Checked 2026-11-15:
- **Capture apps** (AriaCast, AirMusic → AirPlay): Audible blocks Android audio capture. AirMusic
  lists Audible as a known exception, and AriaCast uses the same Android API.
- **Google Cast**: Audible can cast only to real Google Cast devices. Open-source "Chromecast
  receivers" (e.g. Shanocast) rely on copied device certificates that Google has been blocking, and
  they only mirror Chrome tabs; they can't run Audible's receiver app. Not reliable, not used.
- **DLNA / AirPlay / Snapcast**: the Audible Android app has none of these.

So the options for books are:
1. **Music Assistant's Audible provider** (step 2 below): a one-time Amazon sign-in, no API key.
   Then start books by voice ("Hey Orvo, continue my audiobook") or from Music Assistant's web page
   on the phone. Resume position comes from Audible.
2. Cast from the Audible app to the **Living Room speaker** (a real Chromecast). That plays there,
   not on Orvo.

The Spotify and Audible *providers* in step 2 are **optional** now. Spotify only needs one if you
want voice requests like "play my Workout playlist"; Audible needs one to play books on Orvo at all.

## 1. Run the Music Assistant server on your server (Podman)

Copy and paste on your server. This is a rootless Podman container with host networking:

```bash
mkdir -p ~/music-assistant/data
podman pull ghcr.io/music-assistant/server:latest
podman run -d --name music-assistant \
  --network host \
  -v ~/music-assistant/data:/data:Z \
  -e LOG_LEVEL=info \
  --label io.containers.autoupdate=registry \
  ghcr.io/music-assistant/server:latest
podman logs -f music-assistant      # wait for "Starting server on ..." then Ctrl+C
```

Start it at boot with a Quadlet (systemd) unit:

```bash
mkdir -p ~/.config/containers/systemd
cat > ~/.config/containers/systemd/music-assistant.container <<'UNIT'
[Unit]
Description=Music Assistant
After=network-online.target
[Container]
Image=ghcr.io/music-assistant/server:latest
ContainerName=music-assistant
Network=host
Volume=%h/music-assistant/data:/data:Z
Environment=LOG_LEVEL=info
AutoUpdate=registry
[Service]
Restart=always
[Install]
WantedBy=default.target
UNIT
podman rm -f music-assistant          # the Quadlet unit takes over
systemctl --user daemon-reload
systemctl --user start music-assistant.service
sudo loginctl enable-linger "$USER"   # keep it running when you're logged out
```

If Ubuntu's firewall is on (`sudo ufw status`), let the LAN in. Players also open random ports
(AirPlay), and Music Assistant doesn't support firewalled setups:

```bash
sudo ufw allow from <your-lan-subnet> to any port 8095,8097,8927 proto tcp
# (Orvo itself needs nothing here: MA connects out to Orvo on port 8928.)
```

Open the web UI at **http://SERVER_LAN_IP:8095**. Use your server's home-network IP, not a VPN
100.x address, because players stream from MA over the LAN. Create the admin account it asks for.

## 2. Link your accounts (optional; you have to do these sign-ins yourself)

**Spotify**: MA UI → Settings → Music sources → Add a music source → Spotify.
1. Sign in to Spotify in the window that opens (Premium account).
2. Pick the engine:
   - **librespot**: if your account is older than December 2024. Then do the one-time
     playback approval with "Use the Spotify App". Your phone must be on the same Wi-Fi as your server.
   - **Spotify Soloist**: if librespot won't play (newer accounts). Accept the terms, open the
     Soloist API-key page, sign in, *Generate API Key*, paste it into MA, then pair with your
     Spotify app when asked.
3. Wait for the first sync. Your playlists, liked songs, albums and artists show up in the MA library.

**Audible**: MA UI → Settings → Music sources → Add a music source → Audible.
1. Choose your marketplace (United States).
2. Turn off pop-up blocking for the MA page, then click **Authenticate with Audible** and sign in
   with your Amazon/Audible account (including any 2-step code).
3. You'll land on a **"page not found"**. That's expected. Copy the whole URL from the address bar,
   paste it into **Post Login Url**, and click **Verify Audible URL**.
4. MA registers itself as a device on your Audible account. Removing the provider deregisters it.

**Players**: Settings → Players. Check that the speaker you want is listed and enabled.

## 3. Connect Music Assistant to the smart-home server

Settings → Devices & services. **Music Assistant** is usually discovered, so click **Configure**.
If it isn't, use *Add integration → Music Assistant* with server URL `http://127.0.0.1:8095`
(both run on your server with host networking). Sign in with the **MA admin** account. Some actions only
work for admins.

Then:
- Assign each Music Assistant media player to an **area**, so "in the kitchen" works and the
  built-in pause/next phrases find the player.
- Note the player's entity id (Settings → Entities, search "music assistant").

## 4. Install the Orvo music files

```bash
HA_CFG=$(podman inspect homeassistant --format '{{range .Mounts}}{{if eq .Destination "/config"}}{{.Source}}{{end}}{{end}}')
echo "$HA_CFG"                                   # must print your config folder
cp orvo-voice/homeassistant/packages/orvo_music.yaml "$HA_CFG/packages/"
cp orvo-voice/homeassistant/custom_sentences/en/orvo_music.yaml "$HA_CFG/custom_sentences/en/"
podman exec homeassistant python -m homeassistant --script check_config -c /config
podman restart homeassistant
```

(The container name `homeassistant` is a guess. Run `podman ps` to see yours. The `packages:` line
in configuration.yaml is covered in ../INSTALL.md.) No editing needed: the music plays on Orvo. To use
another speaker, set the helper **Orvo music player** to that player's entity id.

Upgrading from the v1.3 files? The old copy had `ORVO_MUSIC_PLAYER` replaced by `sed`. Just copy the
new file over it; the helper replaces that.

Then expose the scripts so the conversation agent can use them: Settings → Voice assistants →
**Expose** → add `script.orvo_play_music`, `script.orvo_play_audiobook`,
`script.orvo_resume_audiobook`, `script.orvo_music_control`. In the **Orvo** pipeline, keep **Prefer handling commands locally**
on, so the exact phrases below are handled instantly and offline.

## 5. What to say

| You say | What happens |
|---|---|
| "Hey Orvo, play my Discover Weekly playlist" / "play the playlist Road Trip" | Spotify playlist |
| "shuffle my Workout playlist" | playlist, shuffled |
| "play some music by Taylor Swift" / "play the artist Queen" | artist mix |
| "play music like Fleetwood Mac" | artist, then endless similar music (radio mode) |
| "play the album Rumours by Fleetwood Mac" / "play the album 1989" | album |
| "play the song Dreams by Fleetwood Mac" | single track |
| "play the audiobook Project Hail Mary" / "read me the book Dune" | Audible title, resumes at your position |
| "continue my audiobook" / "where was I in my book" | last book you listened to, resumed |
| "pause the music" · "resume" · "next song" · "previous track" | the Orvo player |
| "skip ahead" / "go back" (30 s) · "skip forward 2 minutes"… "rewind 45 seconds" | jump within a track/chapter |
| "turn it up" · "quieter" · "set the volume to 30" | Orvo's music volume |
| "what's playing" / "show the music" | Orvo shows its Now Playing screen (handled on Orvo itself) |

Anything phrased more loosely ("put on something chill for studying", "keep going with the space
book") goes to the conversation agent, which can call the exposed scripts.

### Optional: Music Assistant's own voice blueprints
`github.com/music-assistant/voice-support` has an official local blueprint (phrases like "Play the
artist Pink Floyd in the kitchen") and an LLM script blueprint. They overlap with the files here.
Use one or the other for music, not both, or phrases will collide. They don't cover audiobooks.

## Caveats
- Orvo's speaker is small and runs at 16 kHz mono: fine for audiobooks and casual listening, not hi-fi.
  For a party, point the helper at a bigger speaker.
- Loud music near Orvo can make "Hey Orvo" harder to hear. Turn it down a little or say it a bit
  louder; once Orvo hears you the music pauses.
- "Audiobook" on the screen is a guess (long items / titles starting with "Chapter"). Chapter titles
  depend on what Audible's metadata gives Music Assistant.
- Spotify's Development-Mode API rules changed in 2026 (Premium requirement, per-user caps).
  If playlists stop loading, update MA first. Fixes land fast.
- Live audiobook position sync back to Audible may not happen (see the table above).
- Music Assistant runs best on a flat LAN. Orvo, MA and the speakers must share it (no VLANs).
