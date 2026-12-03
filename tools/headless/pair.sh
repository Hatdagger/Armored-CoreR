#!/bin/bash
# Two copies linked over 127.0.0.1 (one --host, one --join), each driven by
# its own ACR_KEYS, a picture from each. For the hub invites (NETPLAY.md).
#   tools/headless/pair.sh <import folder> <work folder> <msA> <keysA> <msB> <keysB> [seconds]
# Pictures: <work>/a.bmp (host) and <work>/b.bmp (guest); logs in <work>/h1, h2.
# ACR_PAIR_RES=320x240 makes both windows small (much faster: 3D menu screens are slow here).
# A copy exits once its picture is taken, which the other sees as PARTNER
# DISCONNECTED: take the earlier picture from the side you are checking.
# Example (host offers versus, guest readies from the pinned row):
#   W=wait,wait,wait,wait,wait,wait
#   tools/headless/pair.sh ~/import /tmp/pair 19000 "$W,$W,left,left,wait,down,wait,ok,wait,ok" \
#                                             17000 "$W,$W,$W,left,left,wait,wait,ok" 23
imp=$1; work=$2; here=$(dirname "$0"); mkdir -p "$work/h1" "$work/h2"
"$here/shot.sh" "$imp" "$work/h1" "$work/a.bmp" "$3" "$4" ${ACR_PAIR_RES:-640x480} --host > "$work/h1/log.txt" 2>&1 &
sleep 1
"$here/shot.sh" "$imp" "$work/h2" "$work/b.bmp" "$5" "$6" ${ACR_PAIR_RES:-640x480} --join 127.0.0.1 > "$work/h2/log.txt" 2>&1 &
sleep "${7:-22}"
pkill -9 -f "build/armored-corer" 2>/dev/null
grep -h netplay "$work/h1/log.txt" | tail -5; echo ---; grep -h netplay "$work/h2/log.txt" | tail -5
