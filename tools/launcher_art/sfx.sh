#!/usr/bin/env bash
# sfx.sh <out folder> <folders of the unpacked games that are there>: the launcher's sounds, from the games' own menus -> sfx_*.ogg (44.1 kHz stereo); bake.py calls it.
# one <sound> <file> [others that may stand in when no game here has it]. A sound nobody has is left out: the launcher is silent there
O=$(realpath "${1:?}"); shift; D=("$@")
one() { local n=$1 p f=; shift; for p in "$@"; do f=$(find "${D[@]}" -iname "$p" | sort | head -1); [ -n "$f" ] && break; done; [ -n "$f" ] || { echo "no sound for $n"; return; }
  ffmpeg -v error -y -i "$f" -map 0:a -map_metadata -1 -af "silenceremove=start_periods=1:start_threshold=-55dB" -t 4 -ar 44100 -ac 2 -c:a libvorbis -q:a 3 "$O/sfx_$n.ogg" < /dev/null; echo "$n $f"; }
C='*click*.ogg'
one move ButtonRollover1.ogg '*rollover*.ogg' "$C"; one ok ButtonClick1.ogg "$C"; one back ButtonClick2.ogg "$C"; one no NotFound.ogg '*wrong*.ogg' '*error*.ogg' '*miss*.ogg' "$C"; one help DialogBox.ogg '*dialog*.ogg' "$C"; one music genericclick.ogg "$C"
one start MissionStart.ogg '*start*.ogg' '*complete*.ogg'; one mpi DrawerSlide.ogg '*slide*.ogg' '*whoosh*.ogg' "$C"; one aa mapicons.ogg '*map*.ogg' "$C"; one esc TombDoorShort.ogg '*door*.ogg' '*slide*.ogg' "$C"; one vq SeaShellFound.ogg '*found*.ogg' "$C"; one home mapwriting2.ogg '*writing*.ogg' '*map*.ogg' "$C"
one door TOMBDOOR.OGG '*door*.ogg' '*slide*.ogg'; one bolt LEVERPOWER.OGG '*lever*.ogg' '*thunder*.ogg'; one land WoodBlockButtonClick.ogg '*wood*.ogg' "$C"; one glass GoodClick.ogg "$C"
