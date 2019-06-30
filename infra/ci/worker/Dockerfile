FROM docker:stable

RUN apk update && apk add python py-pip
RUN pip install oauth2client httplib2

COPY config-copy.py /opt/ci/config.py
COPY job_runner.py /opt/ci/
COPY main_loop.py /opt/ci/
RUN chmod -R 755 /opt/ci/

ENTRYPOINT [ "/opt/ci/main_loop.py" ]