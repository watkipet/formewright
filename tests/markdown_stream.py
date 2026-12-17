# SPDX-License-Identifier: Apache-2.0
"""Read front matter from a pipe without reaching EOF."""

import errno
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import time


def metadata_only(graph):
    header, *definitions = graph.read_text(encoding="utf-8").strip().split("\n\n")

    def definition(name):
        return next(i for i, block in enumerate(definitions) if block.startswith(f'block "{name}" '))

    # The test only requests the prefix. The normal body parser needs further reads.
    definitions[definition("Read the Markdown body draft")] = f'''block "Read the Markdown metadata in isolation" functional 0 0 0 1 0 0 ""
inputs 1
"markdown" text
outputs 1
"draft" block
children 2
"read" {definition("Read Markdown source file")}
"split" {definition("Split YAML front matter from Markdown")}
connections 3
"" "markdown" "read" "markdown"
"read" "enumerable" "split" "enumerable"
"split" "metadata" "" "draft"'''
    return "\n\n".join([header, *definitions]) + "\n"


def connect_writer(pipe, process):
    deadline = time.monotonic() + 5
    while True:
        try:
            return os.open(pipe, os.O_WRONLY | os.O_NONBLOCK)
        except OSError as error:
            if error.errno != errno.ENXIO:
                raise
            if process.poll() is not None:
                raise RuntimeError(process.stderr.read()) from error
            if time.monotonic() >= deadline:
                raise TimeoutError("Formewright did not open the pipe") from error
            time.sleep(0.01)


def main(binary, graph):
    with TemporaryDirectory(prefix="formewright-stream-") as directory:
        folder = Path(directory)
        pipe = folder / "source.md"
        os.mkfifo(pipe)
        metadata_graph = folder / "metadata.ppgraph"
        metadata_graph.write_text(metadata_only(Path(graph)), encoding="utf-8")
        environment = dict(os.environ, FORMEWRIGHT_GRAPH=str(metadata_graph))
        with subprocess.Popen([binary, "markdown-draft", str(pipe)], env=environment,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True) as process:
            try:
                writer = connect_writer(pipe, process)
                try:
                    os.write(writer, b"---\ntitle: first\n---\n")
                    output, diagnostic = process.communicate(timeout=5)
                    if process.returncode or "title: first" not in output:
                        raise RuntimeError(f"Unexpected Formewright output: {output}\n{diagnostic}")
                finally:
                    os.close(writer)
            finally:
                if process.poll() is None:
                    process.kill()


if __name__ == "__main__":
    main(*sys.argv[1:])
