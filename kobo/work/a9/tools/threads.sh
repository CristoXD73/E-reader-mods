# threads.sh PID SECONDS : which threads of a program use processor time (ticks = 1/100 s)
P=$1; s(){ for t in /proc/$P/task/*; do l=$(cat $t/stat 2>/dev/null) || continue; r=${l##*) }; set -- $r; echo "${t##*/} ${12} ${13} $(cat $t/comm 2>/dev/null)"; done; }
s > /tmp/a1; sleep $2; s > /tmp/a2
awk 'NR==FNR{u[$1]=$2;k[$1]=$3;next} {du=$2-u[$1];dk=$3-k[$1]; n=$4; for(i=5;i<=NF;i++) n=n" "$i; if(du+dk>0) printf "%5d (user %d, kernel %d) %s %s\n",du+dk,du,dk,$1,n; T+=du+dk} END{printf "%5d total\n",T}' /tmp/a1 /tmp/a2 | sort -rn | head -${3:-22}
