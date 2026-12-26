#!/bin/sh
# Puts out/default.xbe on a console whose dashboard is running its FTP server,
# in E:\Apps\Netplay Test, and reads it back:  ./send.sh <console address>
set -e
cd "$(dirname "$0")/out"
login=${XBOX_LOGIN:-xbox:xbox}
to="ftp://${1:?usage: $0 <console address>}/E/Apps/Netplay%20Test/"
curl -sS --connect-timeout 4 -m 60 --user "$login" --ftp-create-dirs -T default.xbe "$to"
curl -sS --connect-timeout 4 -m 60 --user "$login" "${to}default.xbe" | cmp - default.xbe && echo "sent and checked"
