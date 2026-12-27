# processor seconds per program so far
for d in /proc/[0-9]*; do read -r l < $d/stat 2>/dev/null || continue; r=${l##*) }; set -- $r; n=$(tr "\0" " " < $d/cmdline 2>/dev/null | cut -c1-38); [ -n "$n" ] || n="[$(cat $d/comm 2>/dev/null)]"; echo "$(( ($12+$13)/100 )).$(( ($12+$13)%100/10 )) s (kernel $(( $13/100 ))) $n"; done 2>/dev/null | sort -rn | head -${1:-22}
