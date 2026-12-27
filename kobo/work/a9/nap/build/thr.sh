# thr.sh PID [N] : processor seconds per thread name
P=$1; for t in /proc/$P/task/*; do read -r l < $t/stat 2>/dev/null || continue; r=${l##*) }; c=${l#*(}; c=${c%)*}; set -- $r; echo "$(( $12+$13 )) $13 $c"; done | sed 's/[0-9A-F]*$//' | awk '{k=$3" "$4; u[k]+=$1; s[k]+=$2; n[k]++} END{for(k in u) printf "%6.1f s (kernel %.1f) x%d %s\n",u[k]/100,s[k]/100,n[k],k}' | sort -rn | head -${N:-16}
