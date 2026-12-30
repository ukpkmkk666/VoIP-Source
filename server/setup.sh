#!/bin/bash
# 只在新建的 VoIP-Lab Debian 13 实验发行版中执行，不改动其他发行版。
set -eu
export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y docker.io docker-compose kamailio
systemctl disable --now kamailio
systemctl start docker
docker compose version
