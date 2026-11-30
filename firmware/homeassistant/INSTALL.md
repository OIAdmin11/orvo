# Installing Orvo's smart-home files (Podman on your server)

These files add the **Orvo screen** controls (face / photos / calendar), the calendar push, the voice
phrases, a routine blueprint and (optionally) music + audiobooks. All copy/paste. Run it from the
folder you unzipped `orvo-v1.3.0.zip` into.

> Orvo has no login and the smart-home server talks *to* Orvo, so all you need is Orvo's address.
> Find it on Orvo's page (http://orvo.local, "Address") or run `:status` on its console.

## 1. Find the config folder and Orvo's IP

```bash
podman ps --format '{{.Names}}  {{.Image}}'            # find the Home Assistant container name
HA=homeassistant                                         # <- change if yours is named differently
HA_CFG=$(podman inspect "$HA" --format '{{range .Mounts}}{{if eq .Destination "/config"}}{{.Source}}{{end}}{{end}}')
echo "config folder: $HA_CFG"
ORVO_IP=192.0.2.50                                     # <- Orvo's address (or orvo.local if mDNS resolves)
curl -s "http://$ORVO_IP/screen" && echo                 # should print {"ready":true,"mode":"face",...}
```

## 2. Turn on packages (only once)

```bash
grep -n "packages" "$HA_CFG/configuration.yaml" || echo "packages not enabled yet"
```

If it says **not enabled** and there is no `homeassistant:` line in the file:

```bash
printf '\nhomeassistant:\n  packages: !include_dir_named packages\n' >> "$HA_CFG/configuration.yaml"
```

If you already have a `homeassistant:` section, add `  packages: !include_dir_named packages`
under it by hand (`nano "$HA_CFG/configuration.yaml"`) instead.

## 3. Copy the files

```bash
mkdir -p "$HA_CFG/packages" "$HA_CFG/custom_sentences/en" "$HA_CFG/blueprints/automation/orvo"
cp orvo-voice/homeassistant/packages/orvo_screen.yaml "$HA_CFG/packages/"
cp orvo-voice/homeassistant/custom_sentences/en/orvo_screen.yaml "$HA_CFG/custom_sentences/en/"
cp orvo-voice/homeassistant/blueprints/automation/orvo/orvo_screen_routine.yaml "$HA_CFG/blueprints/automation/orvo/"
cp orvo-voice/homeassistant/packages/orvo_ramble.yaml orvo-voice/homeassistant/packages/orvo_quiet.yaml orvo-voice/homeassistant/packages/orvo_timer.yaml "$HA_CFG/packages/"
sed -i "s/ORVO_IP/$ORVO_IP/g" "$HA_CFG/packages/orvo_screen.yaml" "$HA_CFG/packages/orvo_ramble.yaml" "$HA_CFG/packages/orvo_quiet.yaml"
podman exec "$HA" python -m homeassistant --script check_config -c /config
podman restart "$HA"
```

`orvo_ramble.yaml` = his goofy stories (built into Orvo; HA only says them, no AI or tokens; needs `orvo_screen.yaml`) and
`orvo_quiet.yaml` = "be quiet" / "unmute", `orvo_timer.yaml` = "dismiss the timer" answers "Okay." (optional). Orvo's address must not change: give him a **DHCP reservation**
on your router, or every `ORVO_IP` above goes stale.

If you already have an `intent_script:` section in configuration.yaml, that's fine: packages merge it.

### Weather card (optional, firmware v1.5.12+)

```bash
podman exec "$HA" grep -oE '"entity_id": ?"weather\.[^"]+"' /config/.storage/core.entity_registry | sort -u   # your weather entities
WEATHER=weather.forecast_home                              # <- pick one from the list above
cp orvo-voice/homeassistant/packages/orvo_weather.yaml "$HA_CFG/packages/"
sed -i "s/ORVO_IP/$ORVO_IP/g; s/WEATHER_ENTITY/$WEATHER/g" "$HA_CFG/packages/orvo_weather.yaml"
podman exec "$HA" python -m homeassistant --script check_config -c /config
podman restart "$HA"
```

Then in the app: Settings → Voice assistants → Expose → add your **weather entity** (so "what's the
weather?" works with both the local and the AI agent) and the **Weather forecast** script (so an AI
agent can answer "will it rain tomorrow?"). Within 10 minutes `curl -s "http://$ORVO_IP/weather"`
shows `"valid":true`; run the *Orvo: keep the weather fresh* automation to push right away.

## 4. Finish in the app

1. **Expose the scripts** (so you can ask in your own words): Settings → Voice assistants → Expose →
   add `Orvo: show the calendar`, `Orvo: start the photo slideshow`, `Orvo: show Orvo's face`,
   `Orvo: control the photo slideshow`, `Orvo: screen back to normal`.
2. In the **Orvo** pipeline, keep **Prefer handling commands locally** on, so the phrases in
   `custom_sentences/en/orvo_screen.yaml` answer instantly.
3. Dashboard: add the **Orvo screen** select entity (`select.orvo_screen`) as a tile.
4. Within 15 minutes, Orvo's page → **Calendar** lists your calendars. Untick the ones you don't
   want on the screen. To push right away, run `script.orvo_push_calendar`.
5. Optional routines: Settings → Automations → Create → *Orvo: screen routine* (blueprint), or copy
   ideas from `examples/orvo_screen_automations.yaml`. Orvo also has its own schedule on its page.

## Test from the command line

```bash
curl -s -X POST "http://$ORVO_IP/screen?mode=calendar"      # calendar
curl -s -X POST "http://$ORVO_IP/screen?mode=photos"        # slideshow
curl -s -X POST "http://$ORVO_IP/screen?action=next"        # next photo
curl -s -X POST "http://$ORVO_IP/screen?mode=face"          # back to the face
curl -s -X POST "http://$ORVO_IP/screen?mode=normal"        # follow schedule / idle again
curl -s "http://$ORVO_IP/screen/config" | python3 -m json.tool
podman exec "$HA" curl -s "http://$ORVO_IP/screen"          # can the server reach Orvo?
```

## Add photos from the command line (optional)

Orvo's page resizes photos for you. To bulk-load a folder from your server instead (needs ImageMagick:
`sudo apt install imagemagick`):

```bash
mkdir -p /tmp/orvo-photos
for f in ~/Pictures/Orvo/*.{jpg,jpeg,JPG,png,heic}; do [ -e "$f" ] || continue
  convert "$f" -auto-orient -resize 880x528^ -gravity center -extent 880x528 -strip -interlace none -quality 88 "/tmp/orvo-photos/$(basename "${f%.*}").jpg"
done
for f in /tmp/orvo-photos/*.jpg; do
  curl -s -X POST --data-binary @"$f" -H 'Content-Type: image/jpeg' "http://$ORVO_IP/photos?name=$(basename "$f" .jpg)"; echo
done
```

## Music + audiobooks
See `music/MUSIC_SETUP.md` (Music Assistant with Spotify and Audible). With firmware v1.4.0 Orvo is
a Music Assistant player itself (Sendspin), so the music package plays through Orvo's own speaker by
default (`media_player.orvo`, overridable with the helper `input_text.orvo_music_player`). The
screen package's mode selector also accepts `music` (Now Playing), e.g.
`rest_command.orvo_screen` with `mode: music`.
