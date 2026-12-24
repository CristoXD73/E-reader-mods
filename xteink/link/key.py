"""Before each build: puts the link's secret key into the program (made once, kept on this Mac only), and the time."""
import os, secrets, time

Import("env")  # noqa: F821  (given by PlatformIO)

folder = os.path.join(os.path.dirname(env.subst("$PROJECT_DIR")), "link")  # noqa: F821
key_file, header = (os.path.join(folder, n) for n in ("link.key", "LinkKey.generated.h"))


def private(path, text):
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as f:
        f.write(text)


if not os.path.exists(key_file):
    private(key_file, secrets.token_hex(32) + "\n")
key = bytes.fromhex(open(key_file).read().strip())
assert len(key) == 32
text = "#pragma once\n#include <cstdint>\ninline constexpr uint8_t MACLINK_KEY[32] = {%s};\n" % ", ".join(map(str, key))
if not os.path.exists(header) or open(header).read() != text:
    private(header, text)
with open(os.path.join(folder, "Build.generated.h"), "w") as f:
    f.write('#pragma once\n#define OUR_BUILD "%s"\n' % time.strftime("%m%d.%H%M"))
