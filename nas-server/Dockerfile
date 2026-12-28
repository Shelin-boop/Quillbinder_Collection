# SPDX-License-Identifier: GPL-3.0-or-later
# The container of Quillbinder Server (0.111.0), for x86-64.
#
# It is not built in this folder: nas-server/packaging/build-image.sh collects the server that was built on Ubuntu 24.04 (root/) and calls
# docker with that folder. In the image are Ubuntu 24.04, the packages named below, and /opt/quillbinder-server: the server, the parts of
# Qt that it uses, and the licenses of both.
FROM ubuntu:24.04

LABEL org.opencontainers.image.title="Quillbinder Server" \
      org.opencontainers.image.description="Keeps Quillbinder's shared projects on a NAS and makes their backups" \
      org.opencontainers.image.source="https://github.com/Shelin-boop/Quillbinder_Collection" \
      org.opencontainers.image.licenses="GPL-3.0-or-later"

# The libraries that Qt's libraries ask for, and the time zones. The packages of OpenGL's start library are unpacked without what they
# depend on: the server draws nothing, and the graphics drivers would make the image more than twice as large. smbclient (0.112.0) reads the
# key file of the encrypted projects from a shared folder of another device (src/KeyPlace.h).
RUN apt-get update \
 && apt-get upgrade -y \
 && apt-get install -y --no-install-recommends tzdata libssl3t64 libglib2.0-0t64 libdbus-1-3 libfontconfig1 libfreetype6 \
        libgssapi-krb5-2 libbrotli1 libx11-6 libxkbcommon0 smbclient \
 && mkdir /tmp/gl && cd /tmp/gl && apt-get download libglvnd0 libglx0 libgl1 libegl1 \
 && for p in *.deb; do dpkg -x "$p" /; done \
 && mkdir -p /usr/share/doc/quillbinder-server \
 && { dpkg-query -W -f '${source:Package} ${source:Version} ${Package}\n'; for p in *.deb; do dpkg-deb -W --showformat='${source:Package} ${source:Version} ${Package}\n' "$p"; done; } \
        | sort -u > /usr/share/doc/quillbinder-server/ubuntu-packages.txt \
 && cd / && rm -rf /tmp/gl /var/lib/apt/lists/* && ldconfig

COPY root/ /

# Everything is there that the server needs (a missing library stops the build here, not on the NAS)
RUN ! ldd /opt/quillbinder-server/bin/quillbinder-server /opt/quillbinder-server/plugins/*/*.so | grep "not found" \
 && /opt/quillbinder-server/bin/quillbinder-server --version && smbclient --version

# QUILLBINDER_CONTAINER: the server does not start when /data or /backups is no folder of the NAS
ENV QUILLBINDER_CONTAINER=1 LANG=C.UTF-8

# Live Sync between the devices, finding one another at home, the setup page, and Live Sync of encrypted projects (with the network of the NAS itself, "host", these lines
# only tell which ports are used)
EXPOSE 50573/tcp 5353/udp 50575/tcp 50577/tcp 50578/udp

HEALTHCHECK --interval=60s --timeout=10s --start-period=60s --retries=3 CMD ["/opt/quillbinder-server/bin/quillbinder-server", "--health"]
STOPSIGNAL SIGTERM
ENTRYPOINT ["/opt/quillbinder-server/entrypoint.sh"]
