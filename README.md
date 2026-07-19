# Forgejo `getrandom()` compatibility shim

Run current Forgejo containers on older Linux hosts—particularly Synology NAS systems using a Linux 3.10 kernel—when bundled Git fails with:

```text
error: unable to get random bytes for temporary file: Function not implemented
```

This repository provides a tiny `LD_PRELOAD` library that implements `getrandom()` and `getentropy()` using `/dev/urandom` (or `/dev/random` for `GRND_RANDOM`). It is compiled inside an Alpine build stage so its musl ABI and architecture match the official Forgejo image.

> **AI authorship:** This project was designed, implemented, documented, and regression-tested by **GPT-5.6-sol** through Hermes Agent, under the direction of [@unmotivatedgene](https://github.com/unmotivatedgene). The fix was validated against the real Forgejo 15 failure on a Synology Linux 3.10.108 host.

## Why the host kernel matters

Docker containers provide their own userspace but share the host kernel. The Forgejo 15 image tested here contains Git 2.52.0. That Git build calls Linux's `getrandom(2)` syscall while creating repositories and temporary files. Linux added that syscall in 3.17; an unpatched 3.10 kernel returns `ENOSYS` (`Function not implemented`).

Disabling seccomp does not help when the syscall is genuinely absent. In the observed failure, both initialized and empty repository creation failed inside Forgejo during normal operations such as:

```text
git add --all
git update-server-info
```

## What this does

The shim intercepts dynamically linked calls to:

- `getrandom()`
- `getentropy()`

Behavior:

- normal requests read `/dev/urandom`;
- `GRND_RANDOM` reads `/dev/random`;
- `GRND_NONBLOCK` applies `O_NONBLOCK`;
- unknown flags return `EINVAL`;
- interrupted reads are retried;
- `getentropy()` preserves its 256-byte limit.

The library is inherited by dynamically linked child processes, including Git, through `LD_PRELOAD`.

## Quick start for Forgejo

Place this repository next to your Forgejo Compose file, then merge these keys into the existing `forgejo` service:

```yaml
services:
  forgejo:
    build:
      context: ./forgejo-getrandom-compat
      dockerfile: Dockerfile.forgejo
      args:
        FORGEJO_IMAGE: ${FORGEJO_IMAGE:-codeberg.org/forgejo/forgejo:15}
    image: ${FORGEJO_COMPAT_IMAGE:-local/forgejo:15-getrandom-compat}
```

Do not add `seccomp:unconfined`; the shim works with Docker's normal security profile.

Build and recreate only Forgejo:

```sh
docker-compose build --pull forgejo
docker-compose up -d --force-recreate forgejo
```

For Docker Compose v2, `docker compose` works equivalently.

### Verify

```sh
docker exec forgejo sh -c '
  test -r /usr/local/lib/libgetrandom-compat.so &&
  git init -q /tmp/getrandom-compat-test &&
  git -C /tmp/getrandom-compat-test update-server-info &&
  rm -rf /tmp/getrandom-compat-test &&
  echo PASS
'
```

Then create a disposable repository through Forgejo and perform a clone/push/pull test before relying on it.

## Updating Forgejo

The compatibility layer does not pin Forgejo internally. `Dockerfile.forgejo` accepts any official Forgejo image through `FORGEJO_IMAGE`.

### Recommended update procedure

1. Read the Forgejo release notes and take a supported backup of Forgejo's database, repositories, configuration, and secrets.
2. Choose a pinned Forgejo tag, for example:

   ```dotenv
   FORGEJO_IMAGE=codeberg.org/forgejo/forgejo:16
   FORGEJO_COMPAT_IMAGE=local/forgejo:16-getrandom-compat
   ```

3. Rebuild against the new base image:

   ```sh
   docker-compose build --pull --no-cache forgejo
   ```

4. Recreate Forgejo:

   ```sh
   docker-compose up -d --force-recreate forgejo
   ```

5. Verify:
   - Forgejo health endpoint and logs;
   - the compatibility library exists;
   - the temporary Git test above passes;
   - repository creation, clone, push, and pull work;
   - expected migrations completed successfully.

6. Keep the previous custom image until the new release and its data migration are proven. Do not assume a database migrated by a newer Forgejo can safely be downgraded without restoring the matching backup.

### Important update notes

- A locally built image will **not** automatically inherit a newer upstream Forgejo image. Rebuild with `--pull` whenever `FORGEJO_IMAGE` changes or its mutable tag is refreshed.
- Prefer explicit version tags rather than `latest`.
- The current build stage targets official Alpine/musl Forgejo images. If Forgejo changes its base libc, update the build stage to match before deploying.
- Re-run the included regression test after every Forgejo or base-image update. A future Git release may restore an old-kernel fallback, making this shim unnecessary.

## Using it with other containers

The source is generic, but a compiled `.so` is not universally portable. Build it inside the same libc family and CPU architecture as the target image:

```dockerfile
FROM alpine:3.23 AS compat-build
RUN apk add --no-cache build-base
COPY getrandom-compat.c /src/getrandom-compat.c
RUN cc -O2 -fPIC -shared -Wall -Wextra -Werror \
    -o /libgetrandom-compat.so /src/getrandom-compat.c

FROM your-alpine-based-image
COPY --from=compat-build /libgetrandom-compat.so /usr/local/lib/libgetrandom-compat.so
ENV LD_PRELOAD=/usr/local/lib/libgetrandom-compat.so
```

Do not copy a musl-built library into a glibc image, or reuse an x86-64 binary on ARM. Compile from source in the target image family.

## Regression testing

The test suite reproduces the old-kernel behavior on a modern host with a seccomp profile that forces `getrandom()` to return `ENOSYS`:

```sh
./scripts/regression.sh
```

Expected result:

```text
stock Forgejo: expected failure observed
compatibility image: PASS
```

This exact test was run successfully against Forgejo 15 before publication.

## Security considerations

- This is a compatibility workaround, not a kernel upgrade.
- `/dev/urandom` is the conventional nonblocking CSPRNG interface on old Linux. Its boot-time blocking semantics differ from modern `getrandom()`; deploy this only on systems whose entropy pool is initialized before Forgejo starts.
- `LD_PRELOAD` affects every dynamically linked process inheriting the environment inside the container. Scope it only to containers that need the workaround.
- Prefer moving the workload to a supported newer kernel when practical.

## License

MIT. See [LICENSE](LICENSE).
