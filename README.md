# sober-badapple

plays bad apple in the roblox f9 console on sober with sound and no root and no ptrace

- the cave sits in libnvidia-glcore cuz nvidia maps its opengl stubs rwx and sober only does vulkan so nobody misses them
- the last Heartbeat job gets a copied vtable and the cave calls RBX::StandardOut::printf from there once per frame
- the vtable and the cave bytes go back when the song ends or when u kill it
- offsets are for libroblox 2.750.2046 and come from my own dump
- after an update printf is the call right after the lea of `Current identity is %d` and it refuses to run if the bytes there are wrong

open f9 in a game and run `./play.sh badapple.mp4` it builds itself the first time
bring ur own video cuz the film isnt mine to upload
its sized for 1440p so on 1080p its `./play.sh badapple.mp4 12 208 61`

- needs an nvidia card and ffmpeg and only driver 620.85.02 is tested
- sober has honeypot pages so dont go scaning its memory this only touches stuff the game uses itself
- f9 keeps every frame so sober eats a few hundred mb extra till u leave
- dont switch games mid song thats the Heartbeat its riding
- `sobercave --f9` should open the console for u but nobody tested it

detection: got thru most of the song once without a kick thats all i know so bans are ur problem

credits
- ring0
