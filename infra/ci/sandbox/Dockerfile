# Copyright (C) 2019 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Creates an image that can check out / build / test the perfetto source. The
# image is used by the Kokoro continuous integration jobs, but is also suitable
# for local development.

FROM debian:buster

RUN set -ex; \
    export DEBIAN_FRONTEND=noninteractive; \
    echo deb http://archive.debian.org/debian buster-backports main > \
            /etc/apt/sources.list.d/backports.list; \
    apt-get update; \
    apt-get -y install python3 python3-pip git curl sudo lz4 tar ccache tini \
                       libpulse0 libgl1 libxml2 libc6-dev-i386 libtinfo5 \
                       gnupg2 pkg-config zip g++ zlib1g-dev unzip \
                       python3-distutils gcc-8 g++-8 \
                       openjdk-11-jdk; \
    apt-get -y install libc++-8-dev libc++abi-8-dev clang-8; \
    update-alternatives --install /usr/bin/python python /usr/bin/python3.7 1; \
    pip3 install protobuf pandas grpcio; \
    gcc-8 --version; \
    g++-8 --version; \
    clang-8 --version; \
    clang++-8 --version; \
    java --version;

# Chrome/puppeteer deps.
RUN set -ex; \
    export DEBIAN_FRONTEND=noninteractive; \
    apt-get update; \
    apt-get -y install gconf-service libasound2 libatk1.0-0 libc6 libcairo2 \
               libcups2 libdbus-1-3 libexpat1 libfontconfig1 libgbm1 libgcc1 \
               libgconf-2-4 libgdk-pixbuf2.0-0 libglib2.0-0 libgtk-3-0 libnspr4 \
               libpango-1.0-0 libpangocairo-1.0-0 libstdc++6 libx11-6 \
               libx11-xcb1 libxcb1 libxcomposite1 libxcursor1 libxdamage1 \
               libxext6 libxfixes3 libxi6 libxrandr2 libxrender1 libxss1 \
               libxtst6 ca-certificates libappindicator1 libnss3 lsb-release \
               xdg-utils fonts-liberation fonts-ipafont-gothic fonts-wqy-zenhei \
               fonts-thai-tlwg fonts-kacst fonts-freefont-ttf

RUN set -ex; \
    export DEBIAN_FRONTEND=noninteractive; \
    apt-get -y install jq python3-jwt python3-requests


RUN set -ex; \
    mkdir -p /ci; \
    groupadd -g 1001 perfetto; \
    useradd -m -d /ci/ramdisk -u 1001 -g perfetto perfetto; \
    apt-get -y autoremove; \
    rm -rf /var/lib/apt/lists/* /usr/share/man/* /usr/share/doc/*; \
    rm -rf /var/lib/apt/lists/* /usr/share/man/* /usr/share/doc/*; \
    rm -rf /root/.cache/;

COPY sandbox.sh /ci/sandbox.sh
RUN chmod -R a+rx /ci/

# Download GitHub Actions runner
RUN set -ex; \
    mkdir /opt/github-action-runner; \
    cd /opt/github-action-runner; \
    RUNNER_URL=$(curl -s https://api.github.com/repos/actions/runner/releases/latest | jq -r .assets[].browser_download_url | grep "linux-x64"); \
    curl -o actions-runner.tar.gz -L "$RUNNER_URL"; \
    tar xzf actions-runner.tar.gz; \
    rm -f actions-runner.tar.gz;

VOLUME [ "/ci/cache", "/ci/ramdisk", "/ci/artifacts" ]
ENTRYPOINT [ "tini", "-g", "--" ]
CMD [ "bash", "/ci/sandbox.sh" ]
