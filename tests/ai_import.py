#!/usr/bin/env python3
"""Tests what needs a model: "import anything", ai.Client and ai(client) functions.
A small server here plays the model, with answers written in advance. Run with: make test"""
import http.server
import json
import os
import subprocess
import sys
import tempfile
import threading

jabu = os.path.abspath(sys.argv[1])
answers = []
requests = []
failures = 0


class Model(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        requests.append({"key": self.headers["Authorization"], "model": body["model"],
                         "text": "\n".join(m["content"] for m in body["messages"])})
        content = answers.pop(0) if answers else "no answer left"
        data = json.dumps({"choices": [{"message": {"content": content}}]}).encode()
        self.send_response(200)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Model)
threading.Thread(target=server.serve_forever, daemon=True).start()
URL = f"http://127.0.0.1:{server.server_port}/v1"
CONFIGURED = {"JABU_AI_URL": URL, "JABU_AI_KEY": "env-key", "JABU_AI_MODEL": "env-model"}


def write(folder, name, text):
    with open(os.path.join(folder, name), "w", encoding="utf-8") as file:
        file.write(text)


def run(folder, command="run", env=CONFIGURED, replies=()):
    answers[:] = replies
    requests.clear()
    clean = {k: v for k, v in os.environ.items() if not k.startswith("JABU_AI_")}
    result = subprocess.run([jabu, command, "main.jabu"], cwd=folder, env={**clean, **env},
                            capture_output=True, text=True, encoding="utf-8")
    return result.returncode, result.stdout, result.stderr


def expect(what, condition, *details):
    global failures
    if not condition:
        failures += 1
        print(f"  ai_import.py: {what}", *details, sep="\n    ")


def project():
    return tempfile.mkdtemp(dir=work)


MAIN = 'import textos\n\nfn main() {\n    // textos.comment\n    print("textos.text {textos.double(4)}")\n}\n'
DOUBLE = "```jabu\npub fn double(x: int): int {\n    return x * 2\n}\n```"

with tempfile.TemporaryDirectory() as work:
    # a module from its use, the first answer doesn't compile
    folder = project()
    write(folder, "main.jabu", MAIN)
    made = os.path.join(folder, "ai_modules", "textos.jabu")
    code, out, err = run(folder, "check")
    expect("check never asks", code != 0 and not requests and "could not find 'textos'" in err, err)
    code, out, err = run(folder, env={})
    expect("without configuration it is the usual error", code != 0 and "jabu install textos" in err, err)
    code, out, err = run(folder, replies=["pub fn double(x: int): int { return y }", DOUBLE])
    expect("writes and fixes", code == 0 and out == "textos.text 8\n" and len(requests) == 2, out, err)
    expect("only the names in the code", requests and "uses from it: double\n" in requests[0]["text"])
    expect("the error goes back", "unknown name 'y'" in requests[-1]["text"])
    code, out, err = run(folder)
    expect("the second time asks nothing", code == 0 and not requests and err == "", err)

    # a new name is added, and what was there stays
    with open(made, "a", encoding="utf-8") as file:
        file.write("// mine\n")
    write(folder, "main.jabu", 'import textos: double, triple\n\nfn main() {\n    print(triple(double(1)))\n}\n')
    code, out, err = run(folder, replies=["pub fn triple(x: int): int {\n    return x * 3\n}"])
    text = open(made, encoding="utf-8").read()
    expect("adds a name", code == 0 and out == "6\n" and "// mine" in text and text.count("fn double") == 1, out, err)
    before = text
    write(folder, "main.jabu", "import textos\n\nfn main() {\n    print(textos.four())\n}\n")
    code, out, err = run(folder, replies=["nope"] * 3)
    expect("a failure leaves the file as it was", code != 0 and open(made, encoding="utf-8").read() == before, err)

    # two modules at once, one that nobody can write
    folder = project()
    write(folder, "main.jabu", "import um\nimport dois as d\n\nfn main() {\n    print(um.a() + d.b())\n}\n")
    code, out, err = run(folder, replies=["pub fn a(): int { return 1 }", "pub fn b(): int { return 2 }"])
    expect("two modules", code == 0 and out == "3\n", out, err)
    folder = project()
    write(folder, "main.jabu", MAIN)
    code, out, err = run(folder, replies=["nope"] * 3)
    expect("gives up after 3", code != 0 and len(requests) == 3 and os.listdir(os.path.join(folder, "ai_modules")) == [], err)

    # ai.configure in the code, and the key that stays out of the question
    write(folder, "main.jabu", MAIN.replace("fn main() {", 'fn main() {\n    ai.configure({ url: "%s", key: "code-key", model: "code-model" })' % URL)
          .replace("import textos", "import textos\nimport jabu/ai"))
    code, out, err = run(folder, env={}, replies=[DOUBLE])
    expect("ai.configure", code == 0 and requests[0]["model"] == "code-model" and requests[0]["key"] == "Bearer code-key", out, err)
    expect("the key is not in the question", requests and "code-key" not in requests[0]["text"])
    os.remove(os.path.join(folder, "ai_modules", "textos.jabu"))
    code, out, err = run(folder, replies=[DOUBLE])
    expect("the environment comes first", code == 0 and requests[0]["model"] == "env-model", out, err)

    # a package of jabu.json is only missing its install; .env is enough to configure
    folder = project()
    write(folder, "main.jabu", MAIN)
    write(folder, "jabu.json", '{"dependencies": {"textos": "1.0.0"}}')
    code, out, err = run(folder)
    expect("a package is installed, not written", code != 0 and not requests and "jabu install textos" in err, err)
    write(folder, "jabu.json", "{}")
    write(folder, ".env", "".join(f"{k}={v}\n" for k, v in CONFIGURED.items()))
    code, out, err = run(folder, env={}, replies=[DOUBLE])
    expect(".env", code == 0 and out == "textos.text 8\n", out, err)

    # clients
    folder = project()
    write(folder, "main.jabu", '''import jabu/ai

struct Bot {
    client: ai.Client
}

fn big(): ai.Client {
    return ai.Client { model: "big" }
}

fn plain(x: int): int ! str = ai "a"
fn made(x: int): int = ai(big()) "b"
fn given(bot: Bot, x: int): int ! str = ai(bot.client) "c"

fn main() {
    ai.configure({ url: "http://127.0.0.1:1", model: "global", system: "be brief" })
    print(plain(1) catch 0)
    print(made(2))
    print(given(Bot { client: ai.Client { model: "own", key: "own-key" } }, 3) catch 0)
    print(big().ask("hello") catch "?")
    print(ai.default().chat([ai.Message { role: "user", content: "one" }]) catch "?")
}
''')
    code, out, err = run(folder, replies=["1", "2", "3", "hi", "bye"])
    expect("clients", out == "1\n2\n3\nhi\nbye\n", out, err)
    expect("the models", [r["model"] for r in requests] == ["env-model", "big", "own", "big", "env-model"], requests)
    expect("the keys", [r["key"][7:] for r in requests] == ["env-key", "env-key", "own-key", "env-key", "env-key"])
    expect("the client is not an argument", "own-key" not in "".join(r["text"] for r in requests))
    expect("the global system", all("be brief" in r["text"] for r in requests))

sys.exit(1 if failures else 0)
