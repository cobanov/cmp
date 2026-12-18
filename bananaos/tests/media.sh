set -eu
mkdir -p "$1"
cd "$1"
# Multiple cues keep seek tests representative of episode subtitles.
for lang in tr en; do
    line='English subtitle'
    if [ "$lang" = tr ]; then line='Deneme • Türkçe altyazı'; fi
    awk -v text="$line" 'BEGIN { for(i=0;i<180;i+=3)
        printf "%d\n00:%02d:%02d,000 --> 00:%02d:%02d,000\n%s\n\n", i/3+1,int(i/60),i%60,int((i+3)/60),(i+3)%60,text }' > "$lang.srt"
done
cat >chapters <<'END'
;FFMETADATA1
[CHAPTER]
TIMEBASE=1/1000
START=0
END=85000
title=Opening
[CHAPTER]
TIMEBASE=1/1000
START=85000
END=180000
title=Part A
END
ffmpeg -loglevel error -y -f lavfi -i 'color=c=0x113a58:s=640x360:r=5:d=180' -f lavfi -i 'sine=duration=180:sample_rate=12000' -i tr.srt -i en.srt -i chapters -map 0 -map 1 -map 1 -map 2 -map 3 -map_chapters 4 -c:v mpeg4 -g 5 -c:a aac -c:s srt -metadata:s:a:0 language=jpn -metadata:s:a:1 language=eng -metadata:s:s:0 language=tur -metadata:s:s:1 language=eng -disposition:s:0 default 'Orbit - 002 - Into the Blue.mkv'
ffmpeg -loglevel error -y -i 'Orbit - 002 - Into the Blue.mkv' -map 0 -c copy -map_chapters -1 'Orbit - 010 - Return.mkv'
cp 'Orbit - 010 - Return.mkv' 'Orbit - 003 - The Signal.mkv'
ffmpeg -loglevel error -y -f lavfi -i sine=frequency=300:duration=30 -metadata title=Signals -metadata artist=Orbit -metadata album=Test sample.flac
printf '[00:00.00]First line\n[00:04.50]Second line\n' >sample.lrc
