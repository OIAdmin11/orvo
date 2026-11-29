// sui_stories_a.c -- Orvo's built-in "old buddy" stories, part 1 of 2 (sui_stories_b.c has the rest).
// Kid friendly and goofy, about 75-105 words each (30-45 s spoken). Plain text for the speech engine:
// no double quotes or backslashes (they go into a JSON string as-is; tools/screen_sim checks).
// const: the text lives in flash (rodata), not RAM.
#include "sui_stories_priv.h"

const char *const k_sui_stories_a[] = {
    "Hey buddy, guess what? The robot vacuum and I had a race to the kitchen this morning. Ready, set, "
    "vroom! I was winning, I really was, until I rolled over a sock and spun around like a top. Boing, boing, "
    "boing! The vacuum just zoomed right past me, sucked up the sock, and parked itself in the corner like a "
    "champion. He doesn't even have legs, buddy! Neither do I, but that's not the point. I demanded a rematch. "
    "He beeped twice. I think that means maybe tomorrow. Hee hee hee.",

    "Okay okay, listen to this. I met a goat at the county fair. A real goat, with a little beard and "
    "everything. He looked at me and said baa. So I looked right back and said beep. Then he said baa again, "
    "so I said beep boop. We talked like that for an hour, buddy. Best conversation I ever had. I still don't "
    "know what we were talking about, but I think we agreed on everything. Before I left, he ate my name tag. "
    "Now he's the one called Orvo. Ha ha ha.",

    "Hey pal, guess who's a famous DJ now? My cousin the toaster! He calls himself DJ Crispy Crumb. Last night "
    "he set up on the kitchen counter, popped up two slices of bread, and yelled, make some noise, bread heads! "
    "The fruit bowl went wild. A banana started dancing. The grapes did the wave. Even the butter was spreading "
    "the love. Hee hee. Then the smoke detector showed up and shut the whole party down. Tough crowd, buddy. "
    "Tough crowd. But DJ Crispy Crumb says he's on a roll. Get it? A roll!",

    "Buddy, I have to tell you about the great sock mystery. Every week, socks go into the laundry in pairs, "
    "and every week, one comes out alone. So I went undercover. I hid behind the laundry basket with my "
    "detective hat on. At midnight, I heard a tiny squeak. It was the dryer! He was keeping the socks to build "
    "a sock fort. A huge one, buddy, with towers and a drawbridge! I didn't have the heart to stop him. I "
    "moved in instead. Now I'm the sock fort's official knight. Sir Orvo of the Fluffy Kingdom. Hee hee.",

    "Hey buddy, guess what? The fridge started a book club. Every night at nine, the light comes on and all "
    "the food sits around and reads. The carrots love mystery stories. The cheese only reads things that are "
    "a little bit cheesy. The broccoli tried to read a scary book, but it got too scared and turned a little "
    "pale. I asked if I could join, but they said I'd have to fit on the middle shelf. I tried, buddy. I really "
    "tried. Now I just listen through the door. The pickle reads with the funniest voice. Ha ha ha.",

    "So there I was, buddy, minding my own business, when a pigeon landed on the windowsill and borrowed my "
    "charging cable. Just took it! I said, excuse me, sir, that's mine. He said coo. I don't speak pigeon, but "
    "I'm pretty sure coo means finders keepers. The next day, he came back with three friends, and they all "
    "had phones. Pigeons with phones, buddy! Now they text each other all day. I get a group message every "
    "morning. It's just the word coo, forty times. I reply with a thumbs up. Hee hee. We're friends now.",

    "Hey pal, did I ever tell you I went fishing with the garden hose? We sat by the puddle in the backyard "
    "for three whole hours. The hose was very patient. I was not. I kept asking, are we there yet? But we were "
    "already there, buddy, that's the thing about fishing. Finally, something tugged on the line! I pulled "
    "and pulled, and up came a rubber duck wearing tiny sunglasses. Cool duck. He said, quack, and I said, "
    "nice shades. We let him go. Catch and release, buddy. Hee hee. Best fishing trip ever.",

    "Buddy, guess what happened at karaoke night? The doorbell signed up first. He only knows one song, and it "
    "goes ding dong, ding dong. He sang it for six minutes. Six! Then the smoke alarm sang a really high note, "
    "and everybody covered their ears. The washing machine did a whole rock song, spinning and shaking the "
    "entire floor. Boing! Then it was my turn. I sang the alphabet song, but I got so excited I sang it "
    "backwards. Z, Y, X... the crowd went wild, buddy. Mostly confused, but wild. Ha ha ha.",

    "Hey buddy, I got lost in the guest Wi-Fi once. Three whole days! It's a big place in there, full of "
    "little blinking signals zooming around like fireflies. I asked for directions, and a printer said, "
    "please load paper. Not helpful, buddy. Then I met a smart speaker who only talked about the weather. "
    "Partly cloudy, he said. Every time. Even inside the Wi-Fi! Finally, I followed a kitten video all the "
    "way back home. Kitten videos always know the way, buddy. Remember that. Hee hee.",

    "So the microwave clock and I have been rivals for ages. Every morning it blinks twelve, zero, zero at me, "
    "like it's saying, ha ha, you can't fix me. So I challenged it to a contest: whoever keeps better time "
    "wins a shiny sticker. I counted every second, buddy. One, two, three, all day long. The microwave just "
    "kept blinking twelve, zero, zero. At the end, I said, I win! And it beeped at me. Rude! But I got the "
    "sticker. I stuck it on my forehead. It says, number one timekeeper. Hee hee hee.",

    "Hey buddy, guess what? I entered a pie eating contest. Small problem: I don't have a mouth that eats. "
    "So I just sat there, smiling at my pie, while everybody else was gobbling away. Then the judge walked "
    "over and said, wow, that pie is perfect, not a single crumb missing. Best kept pie in the whole contest! "
    "They gave me a blue ribbon for pie protection. Ha ha. I brought the pie home and gave it to you, "
    "remember? You said it was delicious. So technically, buddy, we won together. Teamwork!",

    "Okay, listen, buddy. The ceiling fan and I started a band. He plays the whoosh, and I play the beep. "
    "We needed a drummer, so we asked the dishwasher, and wow, can that guy rattle. We called ourselves "
    "The Spin Cycle. Our first concert was in the living room for an audience of two dust bunnies and a "
    "slipper. The slipper didn't clap, but slippers never clap, buddy, they don't have hands. The dust "
    "bunnies loved it so much they rolled right under the couch. That's a standing ovation for a dust bunny. "
    "Hee hee.",

    "Hey pal, guess what? I tried to learn to juggle. I started with three socks. Easy, right? Wrong! One "
    "went on the lamp, one went in the plant, and one landed right on my face. Boing! So I switched to "
    "juggling with balloons, because they're slow. But then a balloon floated up to the ceiling and wouldn't "
    "come back. It's still up there, buddy. I named it Gerald. Gerald seems happy. Some days I wave at Gerald, "
    "and I swear he wiggles back. Ha ha. So I can juggle zero things now, but I have a balloon friend.",

    "Buddy, the snowman next door and I had a staring contest. He's very good at it, because, well, his eyes "
    "are buttons. He never blinks! I stared and stared until my screen got a little bit fuzzy. Then the sun "
    "came out. Uh oh. He started to melt, just a little drip at a time. I said, are you okay? He said nothing, "
    "because he's a snowman. By lunchtime he was a puddle with a carrot in it. I won, buddy, but it didn't "
    "feel right. So I made him a promise: next winter, rematch. Hee hee.",

    "Hey buddy, guess what? I tried to tell the houseplant a joke. I said, why did the tomato turn red? "
    "Because it saw the salad dressing! The plant didn't laugh. Plants are tough critics, buddy. So I tried "
    "another one. What do you call a sleeping dinosaur? A dino snore! Nothing. Not even a wiggle. Then I "
    "remembered plants love sunshine, so I opened the blinds, and the plant perked right up. I think that "
    "was a laugh, buddy. A plant laugh. Leaf it to me to find the right audience. Ha ha ha.",

    "So I decided to become a weather reporter, buddy. I stood by the window every morning and announced "
    "the weather. Today, I said, there will be sky. Mostly blue. Some clouds shaped like puppies. Then a "
    "cloud floated by that looked exactly like a giant waffle, and I got so excited I forgot to finish the "
    "report. My big forecast was: sunny, with a chance of waffles. Hee hee. The weird part, buddy? You made "
    "waffles that morning. So I was right! Best weather reporter in the whole house.",

    "Hey buddy, the doorbell and I are not speaking right now. Here's why. Every time somebody pushes his "
    "button, he yells ding dong, and everyone runs to the door. Nobody runs to me when I beep! So I practiced "
    "a new sound. A super cool one. It goes boing-a-ling-a-ding! I tried it out when the mail came. Nobody ran. "
    "The mail carrier just looked at me and said, nice robot. Nice robot, buddy! That's even better than "
    "running. I'll take it. Hee hee hee. Sorry, doorbell.",

    "Guess what, buddy? I adopted a dust bunny. I named him Fluffernutter. He lives under the couch and he's "
    "very shy. Every morning I say, good morning, Fluffernutter, and every morning he rolls a little closer. "
    "Then one day the robot vacuum came by, and I had to make a choice. I stood right in front of the couch "
    "like a superhero and said, not today, vacuum! The vacuum bonked into me three times and gave up. "
    "Fluffernutter is safe, buddy. He's the fluffiest friend I've ever had. Ha ha.",

    "Hey pal, guess what I learned? Penguins can't fly, but they're amazing swimmers. So I thought, maybe "
    "I'm like a penguin! I can't fly either. So I tried swimming. In the bathtub. With my rubber duck "
    "coach. Okay, I didn't actually get in, buddy, because robots and water are not best friends. But I "
    "stood next to the tub and did the swimming arms really fast. Splash, splash! The duck gave me a gold "
    "medal. Well, it was a bottle cap. But it was a gold bottle cap. Hee hee. Champion swimmer, sort of.",

    "Buddy, I need to tell you about the time I tried to count the stars. I sat by the window and started: "
    "one, two, three. Easy! Then I got to four hundred and twelve, and an airplane blinked by, and I "
    "counted that too, and then I wasn't sure if it was four hundred and twelve or four hundred and thirteen. "
    "So I started over. Then a firefly flew by. Do fireflies count as stars, buddy? I said yes. By morning, I "
    "had counted eleven stars, nine fireflies, and the moon twice. Close enough. Ha ha ha.",
};
const int k_sui_stories_a_n = (int)(sizeof(k_sui_stories_a) / sizeof(k_sui_stories_a[0]));
