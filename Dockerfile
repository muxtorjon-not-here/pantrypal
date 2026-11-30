# PantryPal web server as a container (used by Render.com, works on any Docker host).
# Stage 1 compiles the C++ code and runs the tests; stage 2 only contains the program and the website files.
FROM debian:bookworm-slim AS build
# git: the tests check the cloud backup (DataSync) against a local git repository.
RUN apt-get update && apt-get install -y --no-install-recommends g++ git && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY src ./src
COPY tests ./tests
COPY data ./data
COPY web ./web
COPY build.sh ./
# The image is only built when every test passes.
RUN sh build.sh && ./build/pantrypal_tests

FROM debian:bookworm-slim
# git is used by the cloud backup (PANTRYPAL_SYNC_REPO); curl sends emails / checks Google sign-in;
# ca-certificates for https; ffmpeg turns uploaded MOV/MKV/WMV step videos into MP4 that browsers can play.
RUN apt-get update && apt-get install -y --no-install-recommends git curl ca-certificates ffmpeg \
    && rm -rf /var/lib/apt/lists/* && useradd --create-home pantrypal
WORKDIR /app
COPY --from=build /src/build/pantrypal_server ./pantrypal_server
COPY data ./data
COPY web ./web
RUN mkdir -p /app/state && chown -R pantrypal /app/state
USER pantrypal
# Accounts, user pantries, edits and uploads live in /app/state (kept apart from the shipped files).
ENV PANTRYPAL_STATE=/app/state
# With a wrong token git must fail at once (and say why) instead of waiting for a password prompt.
ENV GIT_TERMINAL_PROMPT=0
ENV PORT=8080
EXPOSE 8080
CMD ["./pantrypal_server"]
