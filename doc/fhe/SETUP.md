# FHE Development Environment

The FHE compiler and runtime library are built as part of the unified ANT-ACE repository. Follow the [root README](../../README.md) for the supported development setup and complete dependency list.

From the repository root, build and enter the supplied development image:

```bash
docker build -t ace-compiler:dev .
docker run --rm -it -v "$PWD:/app" -w /app ace-compiler:dev bash
```

The root [`Dockerfile`](../../Dockerfile) also serves as the package list for a non-containerized Ubuntu setup. Docker installation instructions are available in the [official Docker documentation](https://docs.docker.com/engine/install/).
