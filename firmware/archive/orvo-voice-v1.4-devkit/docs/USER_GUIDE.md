# Orvo's screen: photos, calendar, music and schedules

Orvo's screen can show four things:

| | What it is | Picture |
|---|---|---|
| **Orvo** | Orvo's face (the default) | `screens/1-face.png` |
| **Photos** | your photos as a slideshow, with a little clock | `screens/3-photos.png` |
| **Calendar** | today and the next few days, with a big clock | `screens/2-calendar.png` |
| **Music** | Now Playing: cover, song or book, progress and controls (only while something plays) | `screens/9-now-playing.png` |

Whenever you talk to Orvo, the screen switches to Orvo's face. Saying "Hey Orvo" always works, even
during a slideshow. When Orvo is done talking, the screen goes back to what it was showing, or to
what you asked for.

## Photos

**Add photos:** on your phone, open **http://orvo.local**, scroll to **My photos** and tap
**＋ Add photos**. Pick as many as you like. Orvo fits each one to its screen, so big phone photos are fine.

- Tap **▶** on a photo to show it right now, or **✕** to remove it.
- With a microSD card in Orvo's card slot, there's room for lots of photos (up to 512). Without a
  card, Orvo keeps about 60–90 photos in its own memory.

**Slideshow when nobody's using Orvo:** under **When I'm not busy** you can:
- turn it on or off
- set how long Orvo waits first (default 5 minutes)
- set how long each photo stays up (default 12 s)
- choose *Slow drift* (photos glide gently) or *Crossfade*
- shuffle, show a little clock on photos, turn screen sounds on or off, and set brightness

On the screen (`screens/3b-photos-controls.png`):
- swipe **left / right**, or tap the right / left edge: next / previous photo
- tap the **middle**: controls (previous, pause/play, next, back to Orvo)
- swipe **down**: back to Orvo's face

## Calendar

Say **"Hey Orvo, show my calendar"** or tap **Calendar**. Orvo shows:
- the time and date
- what's next today, with a **Now** tag on anything happening right now
- the next few days

It goes back to Orvo's face after a minute. Tap **📌** on the screen (or say "keep my calendar
up") to keep it there.

Pick which calendars appear under **Which calendars?** on Orvo's page. The list stays up to date by
itself (every 15 minutes).

## Music & audiobooks

Orvo plays your **Spotify** music and your **Audible** books through its own speaker.

**From your phone (Spotify):** on home Wi-Fi, open Spotify, play something, tap the speaker icon
and pick **Orvo**. Orvo plays it and shows Now Playing.

**Start something by voice:** "Hey Orvo, play my Discover Weekly playlist", "play some Taylor
Swift", "play the album Rumours", "play music like Fleetwood Mac", "play the audiobook Project Hail
Mary", "continue my audiobook". You can also pick **Orvo** as the speaker in your music app.

**Now Playing screen** (`screens/9-now-playing.png`): as soon as something starts, Orvo shows:
- the cover (big, with a soft blurred version behind everything)
- the song title, artist and album; for a book (`screens/9c-now-playing-audiobook.png`) the
  chapter, "by" the author and the book title
- a progress bar with the time. Books show the time left in the chapter.

| On the Now Playing screen | |
|---|---|
| Tap **▶ / ❚❚** | play / pause |
| Tap **⏮ / ⏭** | previous / next song (or chapter) |
| Tap **↺30 / 30↻** (books) | back / forward 30 seconds |
| Slide the **volume** bar, or tap the little speakers | quieter / louder (`screens/9b-now-playing-paused-volume.png`) |
| Swipe **left, right or down** | put it away; Orvo goes back to what it was showing |

- Swiped it away? Get it back with a swipe from the calendar, the quick menu's **Music** tile
  (`screens/9f-quick-menu-with-music.png`), or "Hey Orvo, what's playing?".
- When the music stops, Now Playing stays up for about 2 minutes, then the screen goes back to normal.
- Nothing playing? It says so (`screens/9d-now-playing-nothing.png`).
- When you say **"Hey Orvo"**, the music pauses, Orvo's face comes up, and Orvo answers. Then the
  music carries on by itself, unless you asked Orvo to pause or stop it.

**Music voice controls:** "pause the music" · "resume" · "next song" · "previous track" · "skip ahead"
/ "go back" (30 seconds) · "rewind 45 seconds" · "turn it up" / "quieter" · "set the volume to 30".

**Orvo's page → Music & audiobooks:** what's playing (with the cover), play/pause/skip, volume, and:
- *Show what's playing on my screen*: turn off if you don't want Now Playing to pop up by itself
- *When you talk to me*: **Pause, then carry on** (default) or **Just go quiet**
- *Let your music server connect without a code*: on by default. If you switch it off, the page
  shows a linking code to enter once on the music server.

## Touch, anywhere

| Gesture | What it does |
|---|---|
| Swipe left / right | Photos ← Orvo → Calendar → Music (Music only while something plays) |
| Swipe up, or press and hold | quick menu: Orvo / Photos / Calendar / Music, *Keep it up*, *Photos when idle* (`screens/4-quick-menu.png`) |
| Swipe down | back to Orvo's face |
| Tap Orvo's face | Orvo smiles at you |

## Voice

| Say "Hey Orvo, ..." | |
|---|---|
| "show my calendar" / "pull up my schedule" / "put my week on the screen" | Calendar |
| "keep my calendar up" | Calendar, pinned |
| "start the slideshow" / "show my photos" / "be a picture frame" | Photos |
| "next photo" · "previous photo" · "pause the slideshow" · "resume the slideshow" | slideshow controls |
| "what's playing" / "show the music" / "now playing" | Music (Now Playing) |
| "show your face" / "close the calendar" / "stop the slideshow" | back to Orvo |

You can also just ask naturally ("can you put my calendar up for a bit?") and Orvo will figure it out.

## Schedule (routines)

Under **Screen schedule** on Orvo's page, add times like:
- weekdays **7:00–8:30** → **Calendar**
- every day **19:00–21:30** → **Photos**
- evenings → **Music**: Now Playing shows during that time only while something is playing; otherwise Orvo's face

Pick the days, the start and end time, and what to show, then tap **Save schedule**. A time that
ends earlier than it starts (for example 22:00–06:00) runs overnight.

- Whatever you ask for (touch or voice) wins until the next scheduled change.
- Music starting counts as asking: Now Playing comes up, unless you've pinned another screen with 📌.
- Outside scheduled times, Orvo shows its face, and the slideshow comes on when Orvo isn't busy.
- Set your **time zone** under the schedule (Central is the default).

## Good to know
- No photos yet? The Photos screen tells you where to add them (`screens/6-photos-empty.png`).
- Calendar says "No calendar yet"? The calendar link hasn't been set up yet (`screens/7-calendar-not-linked.png`).
- If touches seem upside down, turn on **Screen is upside down (touch)**.
- A short video of everything: `screens/orvo-screen-story.mp4`. Music: `screens/orvo-now-playing-story.mp4`.
- Orvo's speaker is small: great for books and background music. For a party, play on a bigger speaker.
- With music loud, say "Hey Orvo" a little louder. As soon as Orvo hears you, the music pauses.
