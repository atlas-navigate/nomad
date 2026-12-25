#!/bin/bash
# Starts OpenTAKServer with everything in one container, as its installer sets it up: the program, its two helpers, and nginx for the sign-in port.
export SQLALCHEMY_DATABASE_URI=postgresql+psycopg://ots:ots@127.0.0.1/ots OTS_MEDIAMTX_ENABLE=False
until python -c 'import socket; [socket.create_connection(("127.0.0.1", p), 1) for p in (5432, 5672)]' 2> /dev/null; do sleep 1; done
sleep 2
mkdir -p ~/ots
opentakserver &
until curl -s -o /dev/null http://127.0.0.1:8081/Marti/api/tls/config; do sleep 1; done
eud_handler --ssl &
cot_parser &
cert=$HOME/ots/ca/certs/opentakserver
cat > /etc/nginx/sites-enabled/default <<N
server {
  listen 8446 ssl;
  ssl_certificate $cert/opentakserver.pem;
  ssl_certificate_key $cert/opentakserver.nopass.key;
  location /Marti/api/tls {
    proxy_pass http://127.0.0.1:8081;
    proxy_set_header Host \$host;
  }
}
N
exec nginx -g 'daemon off;'
