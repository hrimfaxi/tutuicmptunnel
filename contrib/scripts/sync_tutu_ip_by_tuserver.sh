#!/bin/bash

export TUTU_UID=${TUTU_UID:-102}
export HOST=${HOST:-rack.h}
export COMMENT=${COMMENT:-x360}
export PORT=${PORT:-3322}
export SERVER_PORT=${SERVER_PORT:-3321}
export PSK=${PSK:?PSK environment variable is required}

IP="${IP:-@client_ip@}"
# 默认让服务端用观测到的 UDP 源地址填充 @client_ip@；
# 也可通过 IP 环境变量显式指定地址。
echo local ip: $IP

V() {
  echo "$@"
  "$@"
}

case "$COMMENT" in
  *'"'* | *$'\n'* | *$'\r'*)
    echo "Invalid COMMENT: double quotes and newlines are not allowed" >&2
    exit 1
    ;;
esac

cmd="server; server-add \
  uid $TUTU_UID \
  address $IP \
  port $PORT \
  comment \"$COMMENT\" \
"

V tuctl_client psk "$PSK" server "$HOST" server-port "$SERVER_PORT" <<< "$cmd"

# vim: set sw=2 ts=2 expandtab:
