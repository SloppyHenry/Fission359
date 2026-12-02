# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# A small web server for the browser version of Fission359 (AP-6.7d). Everything runs in the
# visitor's browser; the server only hands out static files.
#
#   docker build -t fission359-web .
#   docker run -d --name fission359-web -p 8359:8080 fission359-web
#
# The folder next to this file must contain `page/` (the CI artifact "fission359-web-selfhost"
# has it, or `scripts/web package` makes it from a local build).

FROM nginx:1.29-alpine

COPY nginx.conf /etc/nginx/conf.d/default.conf
COPY page/ /usr/share/nginx/html/

EXPOSE 8080
HEALTHCHECK --interval=30s --timeout=3s CMD wget -q -O /dev/null http://127.0.0.1:8080/index.html || exit 1
