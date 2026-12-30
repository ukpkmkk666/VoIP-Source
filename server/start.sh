#!/bin/bash
# 用发行版已签名的 Debian 软件包离线生成最小镜像，不依赖 Docker Hub。
set -euo pipefail
cd "$(dirname "$0")"
IP=${1:-$(hostname -I | awk '{print $1}')}
[[ $IP =~ ^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$ ]] || exit 2
DIR=/var/lib/voip-lab
mkdir -p "$DIR"
chmod 700 "$DIR"
umask 077
if [ ! -s "$DIR/accounts" ]; then
 for user in 3001 3002; do echo "$user $(od -An -N12 -tx1 /dev/urandom | tr -d ' ')"; done > "$DIR/accounts"
fi
sed -e "s/LAB_IP/$IP/g" -e "s/SECRET_A/$(awk 'NR==1{print $2}' "$DIR/accounts")/g" -e "s/SECRET_B/$(awk 'NR==2{print $2}' "$DIR/accounts")/g" kamailio.cfg > "$DIR/kamailio.cfg"
kamailio -c -f "$DIR/kamailio.cfg"
if ! docker image inspect voip-kamailio:lab2 >/dev/null 2>&1; then
 tmp=$(mktemp -d)
 mods=(/usr/lib/x86_64-linux-gnu/kamailio/modules/{sl,tm,rr,pv,textops,siputils,maxfwd,auth,usrloc,registrar,nathelper}.so)
 files=(/usr/sbin/kamailio "${mods[@]}")
 mapfile -t libs < <(ldd "${files[@]}" | awk '$2=="=>" && $3~/^\//{print $3} $1~/^\// && $1!~/:$/{print $1}' | sort -u)
 cp -L --parents "${files[@]}" "${libs[@]}" "$tmp"
 mkdir -p "$tmp"/{etc,tmp,run/kamailio}
 tar -C "$tmp" -cf - . | docker import - voip-kamailio:lab2
fi
docker compose -p voip-lab up -d --force-recreate
sleep 1
docker compose -p voip-lab ps
test -n "$(docker compose -p voip-lab ps --status running -q sip)"
echo "SIP UDP $IP:5060"