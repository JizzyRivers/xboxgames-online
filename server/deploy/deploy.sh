#!/bin/bash
# Installs or updates the netplay server on its machine, over SSH as root:
#   server/deploy/deploy.sh root@<your server>
# Restarting it closes the rooms that are open; games already connected
# directly carry on.
set -euo pipefail
target=${1:?usage: $0 root@host}
node_version=v22.12.0
dir=/opt/homebrew-netplay
here=$(cd "$(dirname "$0")/../.." && pwd)

if [ "$(ssh "$target" "$dir/node --version 2>/dev/null || true")" != "$node_version" ]; then
  work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
  name=node-$node_version-linux-x64
  curl -fsS -o "$work/$name.tar.xz" "https://nodejs.org/dist/$node_version/$name.tar.xz"
  curl -fsS "https://nodejs.org/dist/$node_version/SHASUMS256.txt" | grep " $name.tar.xz\$" > "$work/sum"
  (cd "$work" && sha256sum -c sum)
  tar -xJf "$work/$name.tar.xz" -C "$work" "$name/bin/node"
  gzip -c "$work/$name/bin/node" |
    ssh "$target" "install -d -m 755 $dir && gunzip > $dir/node.new && chmod 755 $dir/node.new && mv $dir/node.new $dir/node"
fi
tar -cC "$here/server" server.js package.json | ssh "$target" "tar -xC $dir --no-same-owner -m"
ssh "$target" "cat > /etc/systemd/system/homebrew-netplay.service" < "$here/server/deploy/homebrew-netplay.service"
ssh "$target" "systemctl daemon-reload && systemctl enable -q homebrew-netplay && systemctl restart homebrew-netplay &&
  sleep 2 && systemctl is-active homebrew-netplay && curl -fsS http://127.0.0.1:7476/"
echo
