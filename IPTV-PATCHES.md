# What this fork carries

Jelly5 0.9.0 (https://github.com/02dnot/jelly5, ff78946, 2026-11-29) plus changes made for live TV over a
Jellyfin server on a slow path (130 ms, a few Mbit/s of headroom), each with its measurement in the commit
message:

| commit tag | what |
|---|---|
| JELLY5_AVLATE_V1/V2 | a picture late against the sound is skipped so the picture catches up, with a guard against the sound clock's steps |
| JELLY5_AVLATE_V3 | two in a row, then one shown; the skipping stands down when the pictures cannot come faster than the sound plays, waits while a jump in the sound's timestamps is unheard, starts over after a seek or a pause, and moves the presentation clock with the picture when a run ends; the decision is in `app/engine/media/include/evo_late_skip.h`, tested by `app/tests/host/lateskip.sh` |
| JELLY5_AVLATE_V4 | live streams only: a channel the player opened as live (Jellyfin's IsInfiniteStream or a LiveStreamId); films, episodes, music and recordings are never skipped, so the slow decoders they can bring (AV1 on the CPU, heavy 4K) never meet it |
| JELLY5_AVLATE_V5 | a catch-up, once begun, goes on until the picture is under 0.06 s behind the sound (it stopped under 0.15 s and left the picture 0.12 to 0.20 s behind for minutes); `lateskip=` in the log counts from 0 for each stream |
| JELLY5_AVLATE_V6 | a picture more than 1 s behind the sound (after a splice) is not raced there in runs of two: the queued pictures up to the keyframe at the sound are dropped, and the picture holds until the sound reaches it (it was 4 s of the picture racing to make up 7.6 s) |
| JELLY5_SPLICE_V1 | after FFmpeg's http layer reconnects, a live stream starts over in the middle of a group of pictures; from there the decoder gets nothing until a whole keyframe (at most 3 s), so it neither makes damaged pictures of them nor, as the hardware decoder did three times, refuses everything after |
| JELLY5_LIVEREMUX_V3 | *Automatisk*'s handoff: the channel plays on from its buffer while the server's remux is made ready (PlaybackInfo, then its master and variant playlists, which start the server's job and answer once its first segment is there), and goes over once it is (V4: only then). It went through 8.8 s of the tuning screen and lost the 23 s buffered (2026-11-29, Cartoon Network). A remux made ready and not used is closed |
| JELLY5_AVLATE_V7 | a rebuffer holds the sound with the picture, as the HDMI bitstream path already did: the decoded sound played on for up to 0.5 s while the picture stood, so the picture came back 0.37-0.50 s behind and was raced there (2026-11-29: 0.09 s behind as one began, 0.46 s after it) |
| JELLY5_AVLATE_V8 | a picture that has settled a little behind the sound is caught up too (rule 8 in `evo_late_skip.h`): when the smallest lag of each 2-s window has been over 0.06 s for two windows in a row, one catch-up takes it under 0.02 s. Under 0.15 s nothing began one, and the picture stayed where it settled: 0.07 to 0.11 s behind on Cooking Channel, where it was noticed, and 0.12 to 0.19 s for 8 minutes of Nicktoons until a reconnect (2026-11-30). After a stand-down none begins until a catch-up has reached the sound again |
| JELLY5_AVSTART_V1 | on a live channel the sound clock starts where the sound starts against the picture. Both clocks started from nothing together, and nothing compared the first sound's timestamp with the first picture's: after a seek both start at the target, but a live channel is joined wherever its stream is, and the first picture can only come from the next keyframe (Cooking Channel, 2026-11-30: some 50 pictures refused before the first). That difference stayed for the whole play, and the lag the gate reads did not contain it. Within 1.5 s; the gate then holds a picture that is early by the sound, and the skip catches up one that is late |
| JELLY5_LIVECUSHION_V1 | a live channel played directly refills 2 s at its first rebuffer, 3 s at the next within 120 s, then 4 s (it was 2 s each time: on a feed that comes in bursts, eight rebuffers in 190 s); a playlist keeps 3 s, the open keeps 2 s |
| JELLY5_LIVECUSHION_V2 | and on, while the rebuffers go on: a channel played directly to 6 s, then 8 s; a playlist (the server's remux or transcode) 3, 4, 6, then 8 s; each refill may wait twice its cushion. On 2026-11-29 Cartoon Network's feed came at about 0.6x real time all evening, and all three ways starved every 10-20 s on 3-4 s refills: on a feed that slow the wait is the same in total, and twice the cushion is half as many stops. The engine ends a refill early when a queue is full |
| JELLY5_LIVECUSHION_V3 | a live refill that began in a pause of the feed gives itself its whole time again, once, when packets come back after a gap of 2 s or more. It let the player go at the first packet back with nothing held (`deadline packets=0 held_ms=0`), so the picture moved for a moment and the player stopped again: a second rebuffer for the same pause. On 2026-11-29 (Cartoon Network HD, its feed pausing for 8 to 17 s) nine refills ended so, played directly, through the server's remux and transcoded |
| JELLY5_LIVECUSHION_V4 | a live channel keeps its refill step between stalls, one step down for every ten minutes without one, where it went back to the first after 120 s. On 2026-11-29 Cartoon Network West played directly stopped at 8, 444, 744 and 1171 s, each a "rebuffer #1" with a 2 s refill, where a phone and a browser, further behind live, play it through. Now each takes the next step, and the player ends up about as far behind live as they are. The rule is `app/src/live_cushion.h`, tested by `app/tests/host/livecushion.sh` |
| JELLY5_LIVEHOLD_V1 | Settings, Direkte-TV, *Direkte-TV-buffer* (Live TV buffer): *Av* (the default), 6, 12, 18, 24 or 30 s. A channel's picture starts once that much of it is held, and it plays that far behind what arrives from then on, as a phone or a browser does on the server's HLS (three segments behind the newest, 18 s with Jellyfin's 6 s segments). Jelly5 started on 2 to 3 s: Cartoon Network West, which a phone and a browser played through, held 7 to 13 s in Jelly5 on 2026-11-29 and stopped each time its feed paused for longer than that. Where the feed brings a head start (a provider's connection begins some 20 s back and sends that at once: in 20 of 37 channel starts in the logs, 18 s had arrived within 10 s of the button) the wait is a few seconds; where it comes no faster than it airs, the start waits half the buffer at most, and not under the 8 s it always could, and the first pause makes up the rest, once. The same at a reopen, which joins the channel with nothing held. It needs nothing of the server and acts on a channel played directly and through the remux alike. The rule is `live_cushion::start_hold_us` and `start_wait_ms`, tested by `app/tests/host/livecushion.sh` |
| JELLY5_LIVERETRY_V1 | a channel whose first open fails at once (within 5 s) is asked for once more, 1.5 s later, before the error shows. On 2026-11-29 the first play after a restart got HTTP 500 from the server in 0.7 s; asked for again 3 s later, it played in 1.3 s |
| JELLY5_LIVETIMEOUT_V2 | a live channel played directly waits 20 s for its next bytes before its connection reconnects, not 5 s (FFmpeg's `rw_timeout` and tcp's own `timeout`, which its reads wait for). On 2026-11-29 Cartoon Network's feed paused for 5 to 11 s at a time and then caught up in a burst, while the stack's proxy saw nothing wrong. Each pause past 5 s was a reconnect, and a reconnect starts 20000 bytes before the end of what the server has, which in a pause is where the old connection was: it brought nothing sooner, only those bytes again. That was four to five splices a minute, the hardware decoder refusing keyframes after five, and *Automatisk* over to the server's remux after three. The open and the probe keep their 12 s deadlines; a playlist keeps 5 s |
| JELLY5_HWWATCH_V2 | the hardware decoder watchdog counts the keyframes the decoder refuses: two refused and 2 s without a picture reopen the stream on the software decoder, where it waited 20 s |
| JELLY5_HWWATCH_V3 | a live channel the hardware decoder gave up on (V2's reopen) starts on the software decoder at its next play, for as long as Jelly5 runs; not after a picture taller than 1080p. On 2026-11-29 Cartoon Network HD switched between 768x432 and 1920x1080 as it aired. In five of its eight plays the hardware decoder refused keyframes as the feed came back from a pause, and each reopen cost 3 to 11 s more without a picture; two of the five were the channel's next plays, which met it again within 10 s of playing. The software decoder kept up with the channel's 1080p60 (about 3 ms a picture, 2 late in 85 s) |
| JELLY5_HWWATCH_V4 | the hardware decoder is made afresh mid-stream, on its own memory, as a seek makes it (`slot_renew_decoder`): before an H.264 keyframe whose SPS brings another picture size (what is still inside it is handed on first), and after a refused keyframe from a decoder that had been making pictures, which then gets that keyframe once more. On 2026-11-30 Cartoon Network's feed came back from an 8 s pause, the decoder flagged one picture and refused about 100 in 2.4 s, keyframes too, and the channel was reopened on the software decoder (6.6 s without a picture) |
| JELLY5_HWWATCH_V5 | when the hardware decoder still gives up on a live channel, the software decoder takes over in the stream as it is instead of the channel being reopened: the sound plays on, the queued packets stay, the picture holds until the first keyframe in them. The decode thread swaps the decoders between pictures; the hardware one is closed with the playback. A decoder that gave up outright (the decode loop stopped) is reopened as before |
| JELLY5_PICSIZE_V1 | the shown size of an H.264 picture on the hardware decoder comes from the stream's SPS when the open did not have it, and follows it when the picture changes size (`evo_avc_sps.h`, tested by `app/tests/host/avcsps.sh` on x264's SPSs and three written bit by bit). Cooking Channel opened without one (its first 1.5 s held no SPS) and showed 1920x1088: 8 rows of padding at the bottom, the picture 0.7 % too narrow; a channel opened at 768x432 that went to 1080p would have been cut to 432 rows |
| JELLY5_AVDIAG_V1 | `JELLY5_AVDIAG=1 app/scripts/build.sh`: the engine's log on the console with both clocks, the offset between them and the late skips, for reading a freeze or a desync after the fact |
| JELLY5_LIVEREMUX_V1 | Settings, Direkte-TV, *Pakk om på serveren* (Remux on the server): a channel comes as the server's HLS with its video copied, not as the server's raw live stream, so a dropped connection picks up in the segment it broke off in instead of starting over at the live point (a splice); a playlist's reconnect is not taken for a splice |
| JELLY5_LIVEREMUX_V2 | the same switch's *Automatisk* (Automatic): a channel plays directly, and goes over to the server's remux once reconnects have spliced it three times within two minutes (each at least 10 s after the last one counted); once its remux has played (V4), it starts there for as long as Jelly5 runs (V5: only a remux *Automatisk* chose). *Alltid* (Always) goes there at once, *Av* (Off) never; off at first. The rule is in `app/src/live_remux.h`, tested by `app/tests/host/remuxauto.sh` |
| JELLY5_LIVEREMUX_V4 | a remux that does not play goes back to direct play. One that never opens, shows no picture in 30 s or breaks off for good ends without the error screen: the channel plays directly, and its remux is not tried again for five minutes. *Automatisk* goes over only once the remux is ready, not when the buffer runs low, and stays direct when the server cannot make it. A channel starts on the remux next time only after its remux has played. On 2026-11-29 (Cartoon Network) the switch came with 0.5 s buffered, the remux did not open in 20 s, twice, and the channel stayed on it for the session. The memory is in `app/src/live_remux.h`, tested by `app/tests/host/remuxauto.sh` |
| JELLY5_LIVEREMUX_V5 | *Automatisk* remembers only the channels it moved to the server's remux itself. On 2026-11-29 Cartoon Network had played through the remux under *Alltid*, and then started there under *Automatisk* too, as if it had kept reconnecting, and stalled there every half minute. The rule is `live_remux::starts_on_remux` and `remembers`, tested by `app/tests/host/remuxauto.sh` |
| JELLY5_LIVEREMUX_V6 | a channel's remux is asked for without the *Maks kvalitet* cap: it is asked for to have the channel's own video copied. The cap still holds for a channel asked for without the remux (the switch *Av*), where the server transcodes what is over it as before. With the cap, a channel whose source says more than it (an M3U tuner's channel often says 20 Mbit/s) came back as a 720p transcode, 5 of the 15 remuxes asked for from 2026-11-29 on (`Transcode ContainerBitrateExceedsLimit`, Cartoon Network HD and Boomerang), 6 to 12 s to start and made on the server's processor. Tested by `app/tests/host/routes.sh` |
| JELLY5_LIVEOUTAGE_V1 | a channel played through the server's remux waits out the server's outages: a playlist reload or a segment whose connection is refused, reset, timed out or answered with a 5xx is asked for again every second, for up to 30 s in all for one outage, while the picture plays on from what is held; a stop ends the wait at once, and an answer from the server (a 404, a refused token) is not waited for and ends the outage. After the 30 s every open fails at once again, so the player says the connection was lost as before, half a minute later. The server's address refused every connection for 10 to 14 s at least six times between 2026-11-29 19:32 and 2026-11-30 01:29. The direct stream cannot ride that over (Jellyfin starts a reconnected live stream at its live point: +8.10 s on Cartoon Network HD, +10.58 s on Cartoon Network West), but the remux keeps its last 40 segments, and on 2026-11-29 one fetched the 17.5 s it had missed in a 13.8 s outage and played on where it was. The rule is `app/engine/media/include/evo_live_outage.h`, tested by `app/tests/host/liveoutage.sh` |
| JELLY5_LIVEDEEP_V1 | the first open of a channel's remux starts at the oldest segment its playlist holds (FFmpeg's `live_start_index` 0), not three from the end: with 1 s segments that was a 3 s cushion, and a remux went over to mid-play stopped 3.4, 9.8 and 10.5 s in (2026-11-29). A remux started with the channel (*Alltid*) has the provider's opening backlog in its playlist (the stack's proxy logged new connections starting 6 to 29 s back; direct play held 13 to 14.5 s within seconds of opening), and that is now the cushion, as a phone keeps one. A reopen joins near the live point as before, rather than show again what was seen |
| JELLY5_MANYCONN_V2 | Settings, Avspilling, *Flere tilkoblinger* (Several connections): *Automatisk* (the default) or *Av*. A film or an episode played directly that one connection is too slow for is read over several at once. The console grants a connection a 512 KB receive window however much is asked for, and TCP carries one window a round trip: 26 Mbit/s from a server 160 ms away. On 2026-12-23 a 1080p Blu-ray remux of 41.9 Mbit/s played directly got 26.2 over its one connection and stopped to buffer three times in 81 s; a phone, whose window grows to several MB, plays the same file. A play starts on the one connection as always. When the player has waited for it more than half of a second (three seconds for a file under 25 Mbit/s, a third of one when this server was too slow for such a file before) and got less than twice what the file plays at, the file goes on in pieces over 2 to 12 connections that stay open from one piece to the next, while the one brings what is just ahead, so nothing waits for them. When the several fail it is back to one at the same byte. A server near enough never sees a second connection, and live TV, transcodes, music and files under 10 Mbit/s are read as before. V2 (2026-12-24: a 4K film of 50.6 Mbit/s came in at 47 over V1's six, at 90 one moment and 2 the next, and stopped six times in eleven minutes): twelve connections instead of six, two more a second while the player waits; a window of up to 128 MB from flexible memory, where V1 had room for eight chunks and the reader's place in the slowest one held up the rest; a connection is asked for its next piece before the last has ended, where it lay idle for a round trip; pieces as long as their connection brings in two seconds; and what the reader is at is taken over from a connection that is slow with it. The film is then also read as far ahead as the packets' ring holds, a minute at 50 Mbit/s, whatever *Buffer* says. The reader is `evo_range_io.c`, what FFmpeg reads through is `evo_file_io.c`; tested by `app/tests/host/rangeio.sh` and `fileio.sh` against a server a round trip away that breaks off, stalls, refuses, goes away, begins late and will not take queued requests: every packet as from the disk. Measured besides on lines simulated between two network namespaces, with Linux's own TCP (CUBIC) at both ends, a film of 50.6 Mbit/s played for 100 s over a round trip of 135 to 160 ms, V1 and V2: one packet in 1000 lost, 4 stops and 59 s of waiting, none; a line of 56 Mbit/s, 3 and 21 s, none; one that stands still for 3 s in every 20, 4 and 34 s, none. Such a line of 200 Mbit/s with one packet in 3000 lost carries 59 Mbit/s over V1's six connections and 126 over V2's |
| JELLY5_VDECROOM_V1 | a 4K film gets the hardware decoder at its full pipeline depth at every playback. The decoders kept ready hold 160 to 240 MB of direct memory each at 1080p, 790 MB in all, and from the first playback on the film's packets have 560 to 610 MB of it too: 74 MB were left beside a 4K HEVC Main10 decoder on 2026-12-24, and at the next playback no stretch was long enough for its pictures (`0x80020023` at `[alloc(frame)]`). It was opened at depth 1 instead and decoded 24 of a film's 60 pictures a second: slow motion. Now the decoders nobody is using are put away first, one at a time and VP9's first, and come back (40 to 60 ms each) when the film closes. Should there still be no room, the player says so. `evo_vdec_native.c`, tested by `app/tests/host/vdecroom.sh` with the console's memory and decoder calls played by the test: sixty 4K films in one evening, all at full depth |
| JELLY5_PACE_V1 | each picture of a film or a channel gets its own refresh of the TV. A picture was handed over at its time by the wall clock and drawn as soon as the player's loop saw it, which takes 3 to 6 ms from there to the flip. At 120 Hz a refresh is 8.3 ms, and whenever pictures come due some 2 to 5 ms after one, chance decided whether they made the next: in a model of the two threads 11 to 13 in a hundred were on screen a refresh longer or shorter than their turn, 4 in 10 in the worst plays (24 and 30 pictures a second stay there for a whole film; 60.000 at 59.94 comes by every 8 s). No counter showed it, for nothing is lost that way; it is what makes movement uneven. Now the player's loop tells when it saw a refresh go by, they are numbered, each picture gets the number nearest to its time and is handed over well before it, and its flip waits until the refresh before it has gone by. The rounding of a container's timestamps is taken out, and where pictures take a whole number of refreshes they keep to it until they are clearly nearer to another. In the same model nothing is uneven any more, but for what the rates themselves ask for (60.000 a second at 119.88 Hz: one picture in 500 is a refresh shorter). The L3 panel says *Bilder i tide* (Pictures on time). `app/engine/pp/src/pp_pace.c`, tested by `app/tests/host/pace.sh`, the model and then `pp_playback.c` itself with real threads |
| JELLY5_QUICKSTART_V1 | a film from far away starts in about half the time. From 131 ms away a 4K film took 9.7 s from ✕ to its first picture on 2026-12-24, 7.1 of them to open it: FFmpeg makes a connection anew, four round trips, for each jump in the file (its index, the place to go on from), and only then were several connections begun, after a look at how slow the one was. Now a server one connection was too slow for is remembered (`farServer` in the settings, so from one start of Jelly5 to the next too), and the next film from there is read over as many as the last one came to from its first byte: little ahead while the demuxer jumps about, so that a connection is free for each jump, and as far as there is room once it reads in order. On a line made to be like it, 4.8 s to two seconds of film held became 2.6 to 3.2. When it does not work out it is as before, one connection first. The playback info, the chapters and the segments are asked for at the same time, and the server is told that a title plays while it is opened, not before. `evo_file_io.c`, `evo_range_io.c`, tested by `rangeio.sh` and `fileio.sh` |
| JELLY5_JUMP_V1 | a jump in a film is no stall. With nothing in the queue yet after one, the player took it for a line that fell behind and held for 3 s of film, then 6 at the next jump: 2.4 and 3.2 s to a picture on 2026-12-24, 1.7 where the pictures came in time not to be taken for that. The pictures from the keyframe to the place are now decoded as they come, a wait after them is for one second of film, and *Rebuffringer* counts none of it |
| JELLY5_AVSTART_V2 | a film's sound starts with its picture. It began when the first picture was out of the decoder, some 40 ms before the pictures were moving, and stayed that much ahead to the end of the film (`av=-0.10` in the log's line every 5 s; `-0.01` after one of three jumps in the same film). It waits for the second picture now. And a rebuffer holds a film's sound with its picture, as a channel's (AVLATE_V7) |
| JELLY5_KEEPALIVE_V1 | the app's own requests, and its posters, over connections that stay open for the next one. Each made its own: at 131 ms half a second before the first byte. Up to 16 are kept, for 50 s; one the server has let go of is seen before it is used or a new one is made when it says nothing for 5 s, and what is not to be asked twice is not. Answers in JSON come packed (gzip). What it cannot do (a redirect, a login in the address) goes over FFmpeg's client as before. On a line made to be like it three questions in a row took 0.7 s instead of 1.6, forty posters 1.2 instead of 5.6. `app/src/keep_http.c`, tested by `app/tests/host/keephttp.sh` |
| JELLY5_VDECLEVEL_V1 | the hardware decoder is made for the level an HEVC film above 1080p says it has, where that is more than 5.1: 4K of 100 or 120 pictures a second says 5.2. Refused, it is made for 5.1 as before |
| JELLY5_STACKS_V1 | threads with room to work in. One that asks for nothing has 64 KB of stack on the console (8 MB on a computer), and KEEPALIVE_V1's first form went 69 KB deep in its first request: 188c7fe closed before its first screen (2026-12-24), although every test had passed. Its buffers are in the connection now, a request with a TLS handshake takes 8 KB, and every thread the app starts gets 256 KB (`thread_stack.h`; `spawn` and `run_all` too). `app/scripts/stack-check.py` measures the finished app in every build, thread by thread, and a build that goes too deep is refused |
| JELLY5_SAFESTART_V1 | a start that ends before its menus have been up for 6 s leaves a mark (`starting`, beside the accounts), and the next one sends its requests the old way, through FFmpeg's client, and has the app's own look whatever the theme. A fault in either cannot keep the app from opening twice. Closed with the PS button that early it does the same, once |
| JELLY5_THEMES_V1 | themes (*Settings → Theme*): Glass (Jelly5's own look, as it was), Drowned station, Sunlit reef (the same place by day), Atlantis (CINEMA_V1; it was called Premiere), Arcade, The deep; one by day and one by night, by the console's clock (20:00 to 07:00 at first), and the change takes a minute. A theme is a place behind the pages (`ui/world.h`), a tone for every colour the pages draw with (`gfx/gfx_tone.h`), its own panels and focus, and the name in lights (`ui/sign.h`). What lives there lives (`ui/brood.h`, `ui/shoal.h`): nothing in it is a film. A page with a title's picture for its ground keeps that; the film's own picture is never touched. December's lights, New Year's fireworks and October's pumpkins (`ui/seasons.h`) follow the date, or are there, or not, all the year, as *Seasons* says. Glass costs nothing new; the others 0.3 to 0.7 ms of processor time a frame on a computer. Tested by `app/tests/host/theme.sh` and `jelly.sh` |
| JELLY5_ADRIFT_V1 | a page that nobody has touched for 5 minutes (*Settings → Theme → When nobody is there*, 0 to 30) goes adrift (`ui/adrift.h`): its pictures lift off, and the jellyfish of USEARCH_V1 comes up among them, as large as life. Home, Movies, Shows, Music, Live TV, Search and Settings each have a scene; Movies has a jellyfish of its own, of gold: its tentacles are strips of blank tickets, and each beat of its bell prints some with films, shows and channels (those the guide has; it is asked for if it was not loaded). Some offer a title, or a channel, that ✕ opens; music that plays is on the record in Music's, whichever page it is. In Settings it plays a small game of its own (`ui/adrift_game.h`), and whoever comes by may play it with ✕; the best score is kept. Any other button brings the page back. After half an hour there is less light. In PS VR2 the screensaver stays. Tested by `app/tests/host/adrift.sh` |
| JELLY5_FRIENDS_V1 | those who live behind the pages are the same ones every time, in every theme (*Settings → Theme → Friends*): nine to begin with, fourteen at most, one more born every day or two. Each has a name (or the viewer's own for it), a character it was born with, an age it grows by, others it likes better than the rest, and gets used to the viewer; it sits on the edges of the posters, hides behind them, plays catch, sleeps beside a friend, plays the console's game, comes to the glass, eats what a touch of the touchpad drops, and is let go for good if that is wanted. 49 kinds of them, eight common; the others only come by, uncommon to mythical, very small to very large, and are written into a book when they were seen. R3 puts the page aside to look at them. Something that is won in the game of ADRIFT_V1, seldom and not by chance alone, calls the rare ones. Their bodies are worked out as such bodies move (`ui/medusa.h`: a sheet that bends, a push only while it closes, ropes that slip and drag); their minds are `ui/brood.h`, who they are `ui/friends.h`. What is kept is `friends.json` beside the settings. Tested by `app/tests/host/friends.sh`, with twenty thousand broken files and every kind swimming |
| JELLY5_TIDES_V1 | no place stays as it is (`ui/tides.h`). Over minutes: calm, a current that takes hold of everybody, water that glows, a storm up there with its light and thunder; and now and then something large goes by (`ui/passing.cpp`: a whale and her calf, a ray, a turtle, a shark, a squid, an oarfish and more). Over days: coral grows |
| JELLY5_CINEMA_V1 | the theme *Atlantis*: the great cinema of that city, on the bottom of the sea, which belongs to the jellyfish now. Painted as the potters of Athens painted, black and orange with the Greek key; the gods of ivory and gold, red velvet, seats of mother-of-pearl, the sign over it in the oldest writing there is of Greek (*po-se-da-o*). The picture is this project's own, made by `app/assets/cinema/source/` and kept as five JPEGs, one for each of its lights (1.1 MB), which are put together live: the screen's own light falls on the hall in the colours of what is on it. That is the title the viewer is on, or one of four films of the house, drawn as they run (`ui/cinema.cpp`, `cinema_films.cpp`, `attic.cpp`) |
| JELLY5_EVENING_V1 | what goes on when nobody is there is not bound to the library: evenings of their own (`ui/adrift_evening.cpp`), in the theme's own place: one of them followed about, with its name and what it is at; a hundred tiny ones and more that find together and are a name, the time, a whale, a tree (`ui/smack.h`); a night of lanterns; a race, twice round; northern lights; a storm; and the great one going by with all the others in its wake. A scene goes over into the next after some four minutes |
| JELLY5_WAITING_V1 | what there is to see while a channel or a film is on its way (`ui/waiting.h`), where there were a black screen and three dots: in Atlantis the curtain is down with the channel's logo on its shield, at the station a jellyfish turns the aerial of an old television until the picture comes through, the arcade builds it out of squares, down in the deep somebody comes up with a light. Nothing waits for it: the first picture is shown as soon as there is one, under what is left of it. The questions to the server that the screen stood still for are asked beside it (`meanwhile`). In PS VR2 the curtain hangs before the hall's screen (HALL_V1); in the dark room it is as it was |
| JELLY5_SOUND_V1 | music and sounds in the menus (*Settings → Theme → Their music*, *Sounds*: Off to High). There is no recording: each theme has its instruments, its scale and its chords (`ui/sound.cpp`), and those who live there play it, each a note of its own as its bell closes. Softer after ten in the evening, silent when nobody has been there for an hour, and none in Glass, which has the menus' sounds alone. `app/sound_port.cpp` gives it to the console, and lets go of the port before the player opens its own, for films, channels, music and theme songs alike: some 80 ms if there is anything to be heard, while the film opens. About a hundredth of a processor. Tested by `app/tests/host/sound.sh`, as numbers |
| JELLY5_ROOM_V1 | posters and cards leave room for those who live behind them (*Settings → Theme → Size of the posters*: Large, Medium, Small): with a theme they are 84 % of their size at first, and what they lose is water between them. A grid keeps its six columns. In Glass, and in PS VR2, they are as they were |
| JELLY5_HALL_V1 | PS VR2: a seat in the cinema of Atlantis, in the stead of the dim room (*Settings → Kinosal i PS VR2*, "Cinema in PS VR2": Atlantis, Dark room). The place is CINEMA_V1's, built once more from within and all round (`app/assets/cinema/source/seat.cpp`: the hill one sits on, the colonnade, the city, the dome) and lit by the same path tracer; `develop_seat.py` and `pack_seat.py` cut it into tiles, each a small surface as far away as what is painted on it, with two pictures: with the lamps on, and what the screen throws into it. `ui/hall.cpp` draws those for each eye from where that is, so there is true depth, and a head that leans sees past the columns; the engine calls it between its own passes (`evo_agc_vr_set_hall`), through the UI pipeline that is there. The film's light is the ambilight's, live, each side its own; the house goes dark for a film, and velvet closes in to its format. Who lives there is `ui/company.cpp`: the friends of the menus and some that nobody knows, in the round (`Medusa::s_round`), each drawn for each eye (from four metres on, once for both); they keep off the film and off what is read, sit down beside him, and know when they are looked at. The first of them all has its place at his right hand, with its console. Before the hall is there (it is unpacked on a thread of its own, 2 to 3 s), and in 180° and 360° films, all is as it was. Nothing of it is there on the TV. Some 4 ms of one core a frame, 60 frames a second. Tested by `app/tests/host/hall.sh`: the file whole and damaged, what each eye sees wherever the head is, the lights, and half an hour of those who live there |
| JELLY5_DOVIRANGE_V1 | a Dolby Vision profile 8 file whose compatibility id is 6 (a Blu-ray's HDR10, which many a 4K remux carries) plays directly. Jellyfin 10.11 calls it `DOVIInvalid`, and the device profile did not list that, so the server encoded every such file (`VideoRangeTypeNotSupported`). Its base layer is HDR10 as any profile 8.1's; Jelly5 reads Emby's 6 so already |
| JELLY5_WHY_V1 | the L3 panel's *Hvorfor* (Why) says in words why the server converts a title, a line for each reason, and names the *Maks kvalitet* setting when that is it (*Over Maks kvalitet (20 Mbit/s)*). It showed the server's own `ContainerBitrateExceedsLimit`. `app/src/app/transcode_why.cpp`, tested by `app/tests/host/transcodewhy.sh` |
| JELLY5_FRESH_V1 | what is added to the library while Jelly5 is open shows without starting it again. The home rows were asked for at sign-in, after a playback and after a mark or a favourite, the grids after a playback, and the server's `LibraryChanged` message was not listened to. Now that message, on the socket Jelly5 has open for a phone's commands anyway, has the home rows, the grids (Filmer, Serier and the libraries opened over them), a series' page and the search's results asked for again, 2 s after the last such message and never more often than every 15 s; the server sends it up to half a minute after the last title a scan added. What it could not say (the socket was down, the console slept, a long scan is still under way) is found as well: rows older than five minutes are asked for again while they are looked at, and rows older than a minute as a tab is opened. What comes is swapped in where it is: the focus stays on its title, a grid stays where it was on the screen, and nothing is drawn again when nothing is new. When to ask is `app/src/app/fresh.h`, tested with the socket's messages by `app/tests/host/fresh.sh` |
| JELLY5_USEARCH_V1 | Søk (Search): *Søk hos indeksene* (Search the indexers), a button under the keyboard, on a server with *Unwelcomed Search*, the (private) Unwelcomed IPTV stack's Jellyfin plugin, and for the users it is for. It looks for the typed title at the server's indexers; what they have comes in as each answers, the most seeders first (□ another order, △ another kind, ☰ whether a copy goes to the server too), ✕ sends one, and the row says how that went. *Sendt i det siste* (Sent lately), the second page and what the button opens without a title, shows how each gets on, and opens it once it is in the library. All of it goes through the plugin's own routes with the viewer's Jellyfin sign-in; Jelly5 knows no indexer and no address of the stack. On a server without the plugin, on Emby, and for a user it is not for there is no button. The requests are `app/src/jf/indexers.cpp`, the sheet `app/src/ui/indexer_sheet.cpp`; tested by `app/tests/host/indexers.sh`. In the button's end live the stack's jellyfish and a small console of no make (`app/src/ui/jelly.cpp`): it does as it pleases, starts at a key, and takes the console out when the button has the focus. It is worked out, not played back, and drawn as lines and light (`app/src/gfx/gfx_vector.h`), at most some 115 draws a frame, and 0.3 ms of a PC's processor to work out; `app/tests/host/jelly.sh` lives an hour of its life and looks at everything it draws |

V5 to V8, AVSTART_V1, SPLICE_V1, HWWATCH_V2 to V5, PICSIZE_V1, LIVECUSHION_V1 to V4, LIVETIMEOUT_V2, LIVEOUTAGE_V1 and LIVEDEEP_V1 act only where the late-picture skip does: live TV,
as Settings, Direkte-TV, *Hopp over sene bilder* says. With it *Av* (Off) the player plays as Jelly5 0.9.0 does.
(JELLY5_LIVETIMEOUT_V1, reconnecting a live channel after 3 s of silence instead of 5, was taken out
again: on a feed that pauses often it cut connections that would have gone on, and every reconnect is
a splice. V2 goes the other way.)

LIVEREMUX_V1 to V6 are a switch of their own; with it *Av* (Off) a channel plays as in Jelly5 0.9.0.
LIVEHOLD_V1 is a third: *Av*, as it is at first, starts a channel on the 2 to 3 s it always did (a long test
of the version without it, on 2026-12-23, found live TV steady as it was). All three are in Settings'
Direkte-TV section (Live TV), in every build; Diagnostikk keeps the log's. MANYCONN_V2 has its own in
Avspilling (Playback); with *Flere tilkoblinger* *Av* a film is read as in Jelly5 0.9.0 (and QUICKSTART_V1 has nothing
to remember). PACE_V1 has no switch: it is in every playback, channels too.

Everything else is upstream Jelly5, unchanged. Build it the usual way (`app/scripts/build.sh`); the
diagnostic log is opt-in at build time and not meant for a release build.

## In Jelly5 now

Five of the seven changes this fork carried on Jelly5 0.7.0 went into Jelly5 on 2026-11-26 (released in 0.8.0), with
TheUnwelcomed as their author and plain comments in place of the tags. The code is the same; Jelly5 added
one limit to the watchdog.

| commit tag | in Jelly5 as |
|---|---|
| JELLY5_RCVBUF_V1, V2 | a2b2ad3 Streams: a 1 MB TCP receive buffer on every connection the player opens |
| JELLY5_AVCLOCK_V1 | d2e07af Playback: the sound's clock follows the sound's timestamps across a gap |
| JELLY5_PPCLOCK_V1 | fb8341f pp_clock: re-anchor the timeline when the gated frame is far off it |
| JELLY5_HWWATCH_V1 | 3d9e9db Playback: the decoder watchdog waits for a keyframe before it gives up (added there: 20 s with no picture reopens regardless, for a stream that never marks its keyframes) |

The first versions, all seven on Jelly5 0.7.0, are on the `iptv-live-tv` branch.

## Console test for V3

V3 has run only in the host test's model, not on a console. Use the diagnostic build, so the log says
what happened:

```
JELLY5_AVDIAG=1 app/scripts/build.sh
```

On a shared host with no root, `bash scripts/build-on-shared-host.sh` makes this build, with everything it needs
put under your home folder. It goes on if the terminal closes or the connection drops: run it again to watch it,
or with `status` after it to see where it is or how it ended. Ctrl+C stops it.

`bash scripts/check.sh` does that and checks all that can be checked without the console: the host tests
that need no server, then the build, then the built app (warnings the build did not have before, the
kernel imports, the package's integrity, the title's parameters, and that the app holds this revision's
code). It ends with one line per check. A test that fails, or that the host cannot run, does not keep the
build from being made; only a build that is not whole is not to be installed. All it says is also in
`toolchain/logs/check.log`.

Close Jelly5 with the PS button before deploying. The log is `/data/evoplayer/jelly5-diag.log` (over
FTP).

**Settings, Direkte-TV** (Live TV):

- *Hopp over sene bilder* (Skip late pictures): *Bare direkte-TV* (Live TV only: as without the
  switch), *All avspilling* (All playback: films and episodes too, only to test it there) or *Av* (Off),
  from the next playback; the A/B switch for test 0. It switches the cut, the keyframe wait after a
  reconnect and the watchdog's refused keyframes (V6, SPLICE_V1, HWWATCH_V2) with the skip.
- *Pakk om på serveren* (Remux on the server): below, after these tests.
- *Direkte-TV-buffer* (Live TV buffer): *Av*, 6, 12, 18, 24 or 30 s, from the next channel. How much of a
  channel is held before its picture starts, and how far behind live it then plays (LIVEHOLD_V1). 18 s
  is what a phone or a browser keeps, for a channel whose feed pauses; *Av*, as it is at first, changes
  channels sooner.

**Settings, Avspilling** (Playback):

- *Flere tilkoblinger* (Several connections): *Automatisk* or *Av*, from the next playback (MANYCONN_V2).

**Settings, Diagnostikk** (Diagnostics; a diagnostic build only):

- *Diagnoselogg* (Diagnostic log): on or off, at once. On at first; the row shows the file's size.
  Off for everyday use: then no file is written.
- *Sett et merke i loggen* (Put a mark in the log): a line `===== MARK 1: late-picture skip live TV
  only, live remux automatic, live buffer 18 s, utc=... =====`, to find each test run, and its time to find it in the
  server's logs.
- *Tøm loggen* (Clear the log): the file emptied, to start a test with nothing else in it.

What to read in the log:

- `picture was 0.43 s behind the sound - 9 frame(s) skipped to catch up (now -0.04 s)`: a catch-up,
  one line each, however many runs of two it took. With ` - cut short by a jump in the sound's
  timestamps` on the end, the new guard held it back; that is it working. A catch-up that reads many
  seconds behind right after a reconnect is a few pictures the decoder still held from before it.
- `hardware decoder refuses keyframes - reopening at 46.3 s on the software decoder`: the watchdog
  (V2); the channel plays on, on the CPU, until the next channel.
  Then `jelly5: <channel> starts on the software decoder from now on`, and at that channel's next play
  `on the software decoder from the start` (V3).
- `hardware decoder refuses keyframes at 36.3 s - the software decoder takes over in place`, then `the
  software decoder took over in place - 12 packet(s) dropped to the next keyframe` (V5): no reopen, no
  `P8_01a_SIO_ENTER` after it. `could not be replaced in place` before a reopen line: it fell back.
- `EVO vdec native: decoder made afresh - a keyframe was refused (1 this stream)`, then `the keyframe
  decoded on the fresh decoder` (V4): the hardware decoder kept going, and no watchdog line follows.
- `EVO vdec native: the picture changes size: 768x432 -> 1920x1080 (coded 1920x1088)` with `decoder made
  afresh - a new picture size` (V4, PICSIZE_V1); `picture size from the stream: 1920x1080 (coded
  1920x1088)` when a channel opened at `0x0`: the first frame line then reads 1080, not 1088.
- `picture 0.40 s behind the sound, but pictures come at 0.8x - 8 frame(s) skipped, no skipping for 5 s`:
  a stand-down.
- `picture had settled up to 0.11 s behind the sound - 4 frame(s) skipped to catch up (now -0.01 s)`:
  a picture that stayed a little behind, caught up after about 4 s (V8); at most one in a while, never
  a string of them.
- `live: the first sound is 0.31 s earlier in the stream than the first picture (sound ..., picture ...)
  - the sound clock starts there`: at each open of a channel, how far apart the two started (AVSTART_V1).
  *earlier*: the picture holds that long at about 0.75 s into the channel, once. *later*: the picture
  starts that far behind, caught up as any other lag over about 0.06 s. Under 0.02 s it is `left as it is` (a diagnostic build only).
- In the line every 5 s: `av=`, the picture minus the sound as the player reads them (negative: the
  picture is behind), and `lateskip=`, the pictures skipped so far (`lateskip=0(off)` while Settings
  has the skip off).
- `late-picture skip, splice and decoder guards live TV only - on for this stream` (or `OFF
  (Settings)`): at every open and seek, which way the switch is.
- `picture 7.63 s behind the sound - 412 packet(s) cut, on to the keyframe 7.41 s ahead`: the cut (V6).
- `P8_03_REBUFFER target_ms=3000` (then 4000, 6000, 8000) beside `starving at ... rebuffer #2`: the
  cushion growing (LIVECUSHION_V1, V2). Stalls minutes apart keep climbing (`rebuffer #2`, `#3` ...)
  where they went back to `#1` after 120 s; ten minutes without one takes a step back (V4).
- `nuvio: live: the channel did not open (0.7 s) - asking for it once more`, then `jelly5: <channel>
  again - it did not open`: the one retry (LIVERETRY_V1). After a rebuffer, a catch-up should read under about 0.25 s behind, or
  there should be none (V7); it read 0.37-0.50 s before.
- `stream spliced by a reconnect - 37 packet(s) dropped up to the next keyframe`: the keyframe wait
  after a reconnect; `with no keyframe in sight, fed on` when it gave up after 3 s.
- `bc P8_03_REBUFFER_AGAIN data back after 9400 ms`: a refill that began in a pause starting its wait over when
  the feed came back (LIVECUSHION_V3); the `P8_03_PREBUFFER_DONE` after it should read `filled`, not
  `deadline packets=0`.
- `bc P8_01c3_RW_TIMEOUT 20000000` as a channel opens: its connection waits 20 s for the feed
  (LIVETIMEOUT_V2). A pause in the feed is then a `starving ... rebuffer` with no `IO error: Operation
  timed out` or `Will reconnect at` before it, and `buf=` in the next 5-s line jumps when the burst
  comes. `Will reconnect at` on a channel played directly now means 20 s with nothing.
- `nuvio: net: a file of 41.9 Mbit/s, 45.6 GB: over one connection, and over several where that is too
  slow` as a film opens, then, where it is, `nuvio: net: one connection brings 26.4 Mbit/s, too slow for a
  file of 41.9 - on over 5 from byte ...` about a second later (MANYCONN_V2). `net=12/92.3` at the end of the
  line every 5 s: the connections, and the Mbit/s the player had from them (the film's own once the buffer
  is full); `net=0/...` for what is not read this way.
- `nuvio: net: 12 connections, 11.8 of them bringing 84.0 Mbit/s; waited for 97 % of the time, 3.1 of 128 MB
  ahead; round trip 136 ms, the server's part 12 ms; 1 taken over, 0 lost`, every 5 s while it reads: what
  holds a film back. Nearly all of them bringing and the player waiting: the line gives no more. Few of
  them bringing, or a large part of the server's: the server is slow with the file (its disk, or the cloud
  it comes from). Waiting for little of the time: the buffer is full, or filling.
- `nuvio: net: a file of 50.6 Mbit/s, 38.5 GB: over 12 connections from the start, as the last one from there`
  instead of `over one connection, and over several where that is too slow` (QUICKSTART_V1). `first frame ...
  after 3.1 s` says how long the opening took.
- `nuvio: pace: 119.881 Hz, 60.000 pictures/s: 300 shown, 0 not at their refresh, 0 never seen, 1 without one of
  their own; handed over 11.2 ms before`, every 5 s (PACE_V1). *Not at their refresh*: drawn too late, or a
  refresh missed; a few after a jump or a pause are to be expected, some in every line are not. *Never seen*:
  another came before it was drawn. *Without one of their own*: the film has more pictures than the TV
  refreshes; a film of 60.000 at 59.94 Hz one every 17 s.
- `nuvio: after the jump to 1093.9: waiting for a second of film` instead of `starving ... rebuffer` (JUMP_V1).
- `EVO vdec native: HEVC10 3840x1600: no memory at [alloc(frame)]`, `VP9 decoder put away to make room`, then
  `OPEN ok ... pipeline=4`, and `VP9 decoder back at 1920x1088` after the film (VDECROOM_V1). `retrying at
  depth 1` and `pipeline=1` for 4K means that there was no room even so.
  `several connections failed at byte ... (why) - on over one`: it went back; `, for the rest of this
  file` when the server itself refused.
- `remote: the library changed: 3 added, 0 gone, 1 updated` when the server says so, and `jelly5: asking
  for what is new (the library changed)` 2 s later (FRESH_V1); `(the rows are old)` where only time had
  passed. `remote: listening` must come before either: without the socket there is only the second.
- `live: open <channel> LiveStreamId=... utc=...` and `live: stop LiveStreamId=... utc=...`: the
  channel's stream by the id Jellyfin and the stack's helpers log it under (`clean-transcodes2.sh`
  writes `LiveStreamId=...` too); grep both logs for it. utc= is the console's clock in epoch seconds
  (`date -d @<utc>` on the server).

0. **Proof that it is needed**: the same reconnect with the skip off and on. Settings: Diagnostikk,
   *Tøm loggen*; Direkte-TV, *Hopp over sene bilder*, *Pakk om på serveren* and *Direkte-TV-buffer* to *Av*;
   Diagnostikk, *Sett et merke i loggen*. Start a channel, cut the
   console's network for about 10 s, let it come back, and watch it for two minutes. A channel whose
   feed stalls by itself every minute or two does the same with no cable pulled: watch it for about
   10 minutes instead. Expected with the skip off: `av=` settles around −0.3 to −0.5 after each freeze
   and stays there (the 18 minutes of 2026-10-18), the lips visibly late. Then stop, Settings:
   Direkte-TV, *Hopp over sene bilder* to *Bare direkte-TV*; Diagnostikk, *Sett et merke i loggen*;
   and the same again: test 1.
   If `av=` comes back to about 0 with the skip off too, this build does not need the skip on this
   path, and the log of that run is what to keep.
1. **A reconnect on Live TV**, what the skip is for. Play a channel, cut the console's network for about
   10 s, let it come back. Pass: a catch-up line within about a second of the picture returning,
   then `lateskip=` stays flat, `av=` stays near 0 and the lips match. Fail: `av=` stuck
   around −0.3 to −0.5 (the skip did nothing), or `lateskip=` still climbing a minute later with no new
   drop (the loop V3 ends).
2. **A 60 fps channel**, 10 minutes with no drops. Pass: `lateskip=` stays at 0 (the sound clock's steps
   alone skip nothing).
3. **Films are left alone**: a 1080p file and a 4K HDR remux, direct play, with *Bare direkte-TV*. Seek,
   pause and resume, play at 2×. Pass: `late-picture skip live TV only - off for this stream` at each
   open and seek, `lateskip=0(off)` throughout, and it plays as on Jelly5's own build.
4. **A decoder that cannot keep up**, why Jelly5 left the skip out: a 4K AV1 file (decoded on the CPU).
   With *Bare direkte-TV* the skip never touches it (as test 3). Only to test the stand-down itself:
   *All avspilling*, then the same file. Pass: if the picture falls behind, stand-down lines 5, 10, 20,
   40 and 60 s apart, never a string of catch-up lines. Back to *Bare direkte-TV* afterwards.
5. **A rebuffer on a channel**: throttle the network during a channel until it buffers. Pass: after the
   buffering the picture goes on smoothly, with at most one catch-up line.
6. **HDMI bitstream** to a receiver, if you use it: plays and seeks as before.
7. **A channel whose feed pauses** (LIVETIMEOUT_V2): Cartoon Network as on 2026-11-29, *Pakk om på
   serveren* on *Av* or *Automatisk*, 10 minutes. Pass: `P8_01c3_RW_TIMEOUT 20000000` at the open, no
   `Will reconnect at` while it plays, and the rebuffers thin out as `buf=` grows after each pause (the
   player falls back behind the live point by the longest pause). Then *Hopp over sene bilder* to
   *Av*: no `P8_01c3_RW_TIMEOUT` line, and the reconnects of before.
8. **Lip sync on a channel with faces** (AVSTART_V1, AVLATE_V8): Cooking Channel or a news channel, open
   it five times, a minute each. Pass: the mouths match the words each time; each open logs `live: the
   first sound is ...`, and within the first 10 s one or two catch-up lines at most; `av=` in the 5-s lines
   reads within about 0.05 s of 0 from then on. Then *Hopp over sene bilder* to *Av* for one open: no
   `the first sound is` line, and `av=` where it settles, as before.
9. **A channel that changes size or whose feed pauses** (HWWATCH_V4, V5, PICSIZE_V1): Cartoon Network,
   10 minutes. Pass: no `reopening at` line and no new `P8_01a_SIO_ENTER` while it plays; each
   `decoder made afresh` is followed by pictures (`framesout=` rising in the heartbeat), or by `takes
   over in place`. `first frame` reads 1080 rows at every open.

10. **A channel whose feed pauses, held like a phone holds it** (LIVEHOLD_V1): *Direkte-TV-buffer* 18 s,
   Cartoon Network West (or any channel that stopped now and then), 20 minutes, first with *Pakk om på
   serveren* *Alltid*, then *Av*. Pass: each open logs `the picture starts once 18 s are held, or after
   9 s`, the loading screen's bar fills, and `P8_03_PREBUFFER_DONE` follows with `filled ... held_ms=18000`
   within a few seconds where the feed brought a head start, or `deadline` with what 9 s brought where
   it did not; `buf=` in the 5-s lines then stays over about 10 s and no `starving at` follows (one,
   soon after a `deadline` start, makes up what was short). Five channel changes: none takes more than
   about 10 s longer than with the buffer *Av*. Then *Av* for one open: no `the picture starts once`
   line, `target_ms=2000` (3000 through the remux), as before.

11. **A film that stopped to buffer** (MANYCONN_V2): the films of 2026-12-23 and 24, or any of 40 Mbit/s or more,
   *Maks kvalitet* on *Automatisk (maks)*, *Flere tilkoblinger* on *Automatisk*, ten minutes. Pass: the L3
   panel says *Direktespilling* and *Nettverk* (Network) up to `12 tilkoblinger` with more Mbps than
   *Beholder* (Container) until the buffer is full; *Buffer* climbs past 30 s; *Rebuffringer* stays 0. Then
   skip 30 s ahead three times, jump to the middle, pause for two minutes and go on: it plays on each
   time within a few seconds. Then a second film, and one resumed in the middle. Then *Flere
   tilkoblinger* to *Av* for one minute of the same film: no `nuvio: net:` line, and it stops to
   buffer as before.
    And **a 4K film after an evening of other things** (VDECROOM_V1): three channels, two episodes, then a 4K film
   resumed in the middle, twice. Pass: it plays at full speed each time, and the log has `pipeline=4`.
12. **A 4K film that the server converted** (DOVIRANGE_V1, WHY_V1): the L3 panel's *Metode* reads
   *Direktespilling*. If it still reads *Transkodet av serveren*, *Hvorfor* says why, in words.
13. **Something new in the library** (FRESH_V1): stay on the home screen while a film is added on the
   server. Pass: within about a minute of Jellyfin having it, it is first in its *Nylig lagt til* row, and
   what had the focus still has it. The same on Filmer, sorted by *Nylig lagt til*: at the top it appears
   first; further down the grid does not move. Then put the console in rest mode, add another, and wake
   it: it is there within a minute or two.
14. **Unwelcomed Search** (USEARCH_V1): Søk, a title, down to *Søk hos indeksene*, ✕. Pass: results within a
   few seconds and more of them as the slower indexers answer, the focus staying on its row; ✕ on one:
   *Sender …*, then *Sendt*; R1: it is first in *Sendt i det siste*, and once it is in the library ✕ opens it
   there. As a user the plugin is not for there is no button. Then leave Søk open for five minutes with the
   jellyfish in sight: the menus stay as quick as before.

15. **Even movement** (PACE_V1): the 4K film of 60 pictures a second for five minutes, then one of 24, then a channel.
   In each a slow pan or a scrolling text. Pass: it glides, without a hitch now and then; L3: *Bilder i tide* (Pictures
   on time) `300 av 300`, one or two fewer now and then. Pause and go on, jump, open the panel and close it: back to all
   of them within ten seconds. With 60 Hz (Settings) and with 120 Hz.
16. **Start, jumps, sound** (QUICKSTART_V1, JUMP_V1, AVSTART_V2): the same film resumed in the middle, twice, then three
   jumps, then Jelly5 closed with the PS button, started, and the film resumed again. Pass: a picture within some 4 to
   5 s of ✕ from the second film on, that one after the restart too, and within 1 to 2 s of a jump; `Rebuffringer`
   (Rebuffers) stays 0; lips and voices together, right after the start and after each jump.
17. **The menus** (KEEPALIVE_V1): Filmer, and quickly down ten rows; a title's page; back; Søk. Pass: the posters come in
   within a second or two. Then rest mode for ten minutes, wake it, and open a page at once: it fills in a few seconds.

The log with the time of each step is the most useful thing to keep; a failed step is worth an issue.

## Remuxing live TV on the server (LIVEREMUX_V1 to V6, LIVEOUTAGE_V1, LIVEDEEP_V1)

Settings, Direkte-TV, *Pakk om på serveren* (from the next channel):

- *Av* (Off, at first): every channel plays directly, as in Jelly5 0.9.0.
- *Automatisk* (Automatic): a channel plays directly until reconnects have spliced it three times
  within two minutes, each at least 10 s after the last one counted. Then it plays on from its
  buffer while the app has the server make its remux ready (V3), and goes over to it once it is
  ready (V4); a rebuffer meanwhile is the one the channel has anyway. When the server cannot make it
  in time, the channel plays on directly. Once its remux has played, that channel starts there for
  as long as Jelly5 runs; a channel that played through the remux because *Alltid* was on does not
  (V5). A run of reconnects during one stall counts once,
  a lone cut of the host's :443 (or two in the two minutes) keeps direct play, and a reconnect that
  brings nothing back (the server away) is no splice, so an outage goes on retrying the direct stream.
- *Alltid* (Always): every channel through the server's remux.
- With either, a remux that does not play is not an error (V4). If it never opens, shows no picture
  in 30 s, or breaks off and six tries fail, the channel plays directly, and its remux is not tried
  again for five minutes.

Through the remux, a channel's PlaybackInfo allows neither direct play nor a direct stream; stream
copy stays allowed. Jellyfin 10.11.4
then answers with the device profile's HLS (MPEG-TS segments, 1 s asked for), and its ffmpeg copies the
video when it is H.264 or HEVC; AAC, AC-3 and E-AC-3 sound is copied too, other sound is encoded (cheap).
Only direct play off is not enough: Jellyfin makes that a progressive remux over plain HTTP, which the
stack's wrapper does not take to its stock remux. Leave the switch off for channels with MPEG-2 or VC-1
video: HLS does not carry them, so the server encodes them. The remux is asked for without the *Maks
kvalitet* cap (V6): with the cap a channel whose source says 20 Mbit/s came back encoded at 720p. For a
channel under the cap, set the switch to *Av*: the server then transcodes it as before.

On Unwelcomed-IPTV the job goes the way a browser's remux does: `ffmpeg-wrapper.sh` takes an HLS job
with no `file:` in its arguments (a transcode has one, in `-profile:v:0`) to its WEBFRONT route: stock
ffmpeg, `omit_endlist+delete_segments`, 40 segments, `-copyts` left out (LIVE_TS_JUMP_V1).

What it changes: a dropped connection to the server resumes in the segment it broke off in, where the
raw stream started over at the server's live point (a jump in the content, which SPLICE_V1 cuts). An
outage of the server's address is waited out for up to 30 s (LIVEOUTAGE_V1), and the player plays on
from what it holds. It holds the provider's opening backlog: a remux started
with the channel (*Alltid*) plays from the oldest segment of its playlist (LIVEDEEP_V1), so it sits as
far behind live as a phone does, and rides over the feed's pauses and the server's outages as a phone
does. With *Direkte-TV-buffer* (LIVEHOLD_V1) the start waits until that much is held, here as on a
channel played directly. What it costs: the start waits for the server's first segment, and each channel
change starts a new job on the server. A remux *Automatisk* goes over to while a channel plays has no backlog to start
from (the server's live stream was opened earlier), so it starts with what it made while it was made
ready, and its first rebuffers build the rest (LIVECUSHION_V4).

What to read in the log:

- `nuvio: live remux automatic - the server's remux after 3 splices within 120 s`: a channel played
  directly with *Automatisk*.
- `nuvio: live: spliced by reconnects 3 times in 35 s - the server's remux is being made ready, 21.2 s
  buffered`, then `the server's remux is ready after 6.9 s - on through the server's remux`,
  `jelly5: <channel> again, through the server's remux` and `jelly5: the server's remux, made
  ready while the channel played`: it went over (V3). `no second stream of the channel` in place of
  `the server's remux is ready`: it went over the old way, this stream closed first.
- `jelly5: the server's remux was not ready after 12.3 s`, then `nuvio: live: the server's remux was
  not made ready (12.4 s) - the channel plays on directly`: it stayed direct (V4), and that channel
  is not tried again for five minutes. `no answer from the server for the server's remux` before it:
  the server was away (a :443 cut), the direct stream rides it out, and the channel is not held
  against.
- `nuvio: the server's remux did not open - back to the channel's direct stream` (or `showed no
  picture in 30 s`, `broke off for good`), then `jelly5: <channel> again, directly - the server's
  remux did not play`: the fallback (V4). The play line after it has no `live remux asked`.
- `jelly5: play <channel> (<id>) DirectStream DirectPlayError - live remux asked`: the server copies
  the video (the player's stats say *Direktestrøm*). `Transcode` there: it encodes.
- On the server, the job's FFmpeg log starts with `Wrapper WEBFRONT: stock + omit_endlist + list=40`
  and has `-codec:v:0 copy`.
- No `stream spliced by a reconnect` lines while it plays: a playlist is not marked.
- `bc P8_01c4_LIVE_START the oldest segment the playlist holds` as a channel's remux opens: it starts
  from the backlog (LIVEDEEP_V1). `buf=` in the 5-s lines then reads well over the 3 s it did.
- `nuvio: live: the server did not answer for the next segment (Connection refused) - asked again every
  1 s for up to 30 s while the picture plays on from what is held`, then `the server answered again after
  12.4 s (13 tries) - the stream goes on where it was`: an outage waited out (LIVEOUTAGE_V1). `did not
  answer in 30.0 s ... left to the demuxer`: one that went on longer; from there the player's own
  `stream broke off` and its retries, as before.

The console test:

1. The switch *Alltid*, *Tøm loggen*, *Sett et merke i loggen*. Play a channel that stalls by itself
   directly (Cartoon Network West) for 15 minutes. Pass: `live remux asked` with `DirectStream` in the
   play line (not `Transcode`, whatever *Maks kvalitet* says: V6), `P8_01c4_LIVE_START` at the open,
   `buf=` past 10 s within the first half minute, then no rebuffers and no jumps in the content, `av=`
   near 0.
2. Cut the console's network for about 12 s (or wait for the server's own outage). Pass: the picture
   plays on through it from what is held; the log has `the server did not answer`, then `answered again
   after`, and no jump in the content after it (a cut longer than the server's 40 s window jumps to the
   live edge, at a segment's start).
3. Change channel five times. Pass: each one opens; on the server no job is left running for a
   channel that was left.
4. The same channel with the switch *Av*, for comparison: the log of each run is what to keep.
5. *Automatisk*: restart Jelly5, play the channel that stalls. Pass: it plays directly, goes over
   within a minute or two of the jumps starting (the lines above), and plays on through the remux.
   Then a channel that plays cleanly (Disney XD) for 10 minutes: it stays direct (`DirectPlay` in the
   play line, no "on through the server's remux"). Back to the first channel: it starts through the
   remux at once.
6. The fallback (V4): *Alltid*, and a channel the server cannot remux in 20 s (Cartoon Network was one
   on 2026-11-29). Pass: after the tuning screen it plays directly, with no error screen; changing
   back to it within five minutes plays it directly at once. With *Automatisk*, a channel that trips
   while its feed is slow stays direct (the `plays on directly` line), with no tuning screen.

## Themes, those who live in them, and pages left alone (THEMES_V1 to ROOM_V1)

What a computer can show has been seen there: every page in every theme, every scene, drawn by a stand-in
for the renderer with its limits (`app/tests/host/drawn.h`). The console test:

1. *Settings → Theme*. Pass: the six windows are alive, moving among them changes the page behind them at
   once, and what is chosen for the day and for the night stays after a restart.
2. Home, a grid, a title's page, Live TV and Search in the theme by night, at 60 and at 120 Hz. Pass:
   scrolling is as smooth as in Glass, all text can be read, and the way down a page has no flicker.
3. A film, a channel and an HDR film from there. Pass: the picture has its own colours (no tint), the
   controls can be read over it, and the theme is there again afterwards.
4. *When nobody is there*, ✕ seven times. Pass: each time another scene; ✕ on what is offered opens that
   title or plays that channel; any other button brings the page back as it was.
5. A page left alone for 40 minutes, and music on for some of them. Pass: it goes on as smoothly as it
   began, there is less light after half an hour, and the page comes back at once.
6. Past the hour the night begins (or set it to the next half hour). Pass: the one theme turns into the
   other over about a minute, with nothing else in its way.

7. Atlantis, by itself for ten minutes, then a grid from one title to the next. Pass: the hall is there a
   second or two after it is chosen, its screen shows the title the viewer is on, and nothing stutters.
8. A channel, a change of channel and a film in each theme. Pass: what is on the screen until the picture
   comes moves all the while; the picture comes no later than before (the log's `zap` line and the time from
   `play pressed` to the first picture), and has its own sound from its first moment.
9. *Their music* and *Sounds* at each of their steps, a film and a title's theme song from there, and back.
   Pass: no crackle in five minutes of scrolling; silence before the film's own sound, also over HDMI
   bitstream; the music is there again afterwards.
10. *When nobody is there*, for half an hour. Pass: one scene goes over into the next, and the evenings among them.
11. *Size of the posters*. Pass: Home, a grid, a title's page and Search follow, and the focus is where it was.

The log says `the theme is N now` and `left alone, scene N`. Should the app ever close by itself before its
menus are up, the next start has no theme (SAFESTART_V1).

## The seat in Atlantis (HALL_V1)

It has been looked at through a headset made of software, which has the engine's own geometry, in every direction
and for each eye. What only a PS VR2 can tell:

1. The headset on, from Home. Pass: after 2 to 3 s the lamps come on from near to far and one sits in the hall;
   what is near is near for both eyes (the arm rests, the pearls on the left, the small console on the right),
   nothing doubles or swims when the head turns, and a head that leans half a metre sees past the columns.
2. The menus there: rows, a title's page, Live TV, Settings. Pass: all text can be read, the big screen shows the
   title one is on, nobody floats between the viewer and the page.
3. L3, then ✕ or the touchpad. Pass: the page goes and comes, and they come for what is thrown to them. One of them
   looked at for two seconds answers.
4. A channel, a wide film, a change of channel. Pass: the curtain, then the picture on the great screen; the hall
   goes dark and has the picture's colours on it, velvet over and under a wide one; no fewer pictures than in the
   dark room (L3: *Pictures on time*). Paused for three seconds, the lamps come up a little.
5. *Settings → Cinema in PS VR2* to Dark room and back, also with a film on (L3 → *Cinema*). Pass: it changes
   within 3 s, and the film goes on.
6. The headset off and on again. Pass: the TV is as it was, theme and all; back in the hall at once.
