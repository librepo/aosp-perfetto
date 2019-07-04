FROM docker:stable

RUN apk update && apk add python py-pip sudo
RUN pip install oauth2client httplib2

COPY tmp/config.py /home/perfetto/config.py
COPY tmp/common_utils.py /home/perfetto/common_utils.py
COPY job_runner.py /home/perfetto/
COPY worker_main_loop.py /home/perfetto/

RUN set -e; \
    echo 'root ALL=(ALL) ALL' /etc/sudoers; \
    echo 'perfetto ALL=(ALL) NOPASSWD: /usr/local/bin/docker' >> /etc/sudoers; \
    addgroup -S perfetto; \
    adduser -S -h /home/perfetto perfetto perfetto; \
    chown perfetto.perfetto -R /home/perfetto; \
    chmod -R 755 /home/perfetto;

USER perfetto:perfetto
WORKDIR /home/perfetto

ENTRYPOINT [ "/home/perfetto/worker_main_loop.py" ]