# calypso-server: one static binary and nothing else. The first stage builds and tests it and is thrown away. See README.md.
FROM rust:1-alpine AS build
RUN apk add --no-cache musl-dev
WORKDIR /src
COPY Cargo.toml Cargo.lock ./
COPY src ./src
# if a test fails there is no new image, and the server that is running stays as it is
RUN cargo test --release --locked && cargo build --release --locked

FROM scratch
COPY --from=build /src/target/release/calypso-server /calypso-server
# nobody: it needs no rights and no home, only the files in etc and the folder keep (compose.yml)
USER 65534:65534
# what it keeps is on the disk before anybody hears of it, so nothing has to be saved at the end (and as process 1 it would not hear SIGTERM)
STOPSIGNAL SIGKILL
ENTRYPOINT ["/calypso-server"]
