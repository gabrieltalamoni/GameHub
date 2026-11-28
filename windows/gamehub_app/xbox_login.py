"""Autorização no navegador; recebe o retorno somente na interface local do PC."""
import json
import threading
import time
import webbrowser
from http.server import HTTPServer, BaseHTTPRequestHandler
from urllib.parse import urlsplit, parse_qs
from urllib.request import Request, urlopen


def connect(base, callback):
    def worker():
        server = None
        try:
            outcome = []
            expected = {"state": ""}
            def post(payload):
                request = Request(base + "/api/consoles", data=json.dumps(payload).encode(),
                                  headers={"Content-Type": "application/json"}, method="POST")
                with urlopen(request, timeout=85) as response:
                    return json.load(response)

            class Handler(BaseHTTPRequestHandler):
                def log_message(self, *args):
                    pass  # o endereço de retorno contém um código de autorização

                def do_GET(self):
                    parts = urlsplit(self.path)
                    query = parse_qs(parts.query)
                    if parts.path != "/auth/callback" or query.get("state", [""])[0] != expected["state"]:
                        self.send_error(400, "Retorno invalido")
                        return
                    if query.get("error"):
                        outcome.append({"ok": False, "message": "A autorização foi cancelada."})
                    elif query.get("code"):
                        try:
                            outcome.append(post({"console": "xbox", "action": "auth_complete", "state": expected["state"],
                                                 "code": query["code"][0]}))
                        except Exception:
                            outcome.append({"ok": False, "message": "Não foi possível entregar a autorização ao Pi."})
                    else:
                        return self.send_error(400, "Codigo ausente")
                    body = ("<!doctype html><meta charset=utf-8><title>GameHub</title><h1>GameHub</h1><p>" +
                            ("Conta conectada. Pode voltar ao aplicativo." if outcome[-1]["ok"] else
                             "Não foi possível conectar. Veja a mensagem no aplicativo.") + "</p>").encode()
                    self.send_response(200)
                    self.send_header("Content-Type", "text/html; charset=utf-8")
                    self.send_header("Content-Length", str(len(body)))
                    self.end_headers()
                    self.wfile.write(body)

            server = HTTPServer(("127.0.0.1", 8080), Handler)
            server.timeout = 1
            auth = post({"console": "xbox", "action": "auth_start"})
            expected["state"] = auth["state"]
            webbrowser.open(auth["url"])
            deadline = time.monotonic() + 600
            while not outcome and time.monotonic() < deadline:
                server.handle_request()
            callback(outcome[0] if outcome else {"ok": False, "message": "O login expirou. Tente novamente."})
        except OSError:
            callback({"ok": False, "message": "Não foi possível abrir o retorno local. A porta 8080 pode estar ocupada."})
        except Exception:
            callback({"ok": False, "message": "Não foi possível iniciar o login. Confira a conexão com o Pi."})
        finally:
            if server:
                server.server_close()
    threading.Thread(target=worker, daemon=True).start()


if __name__ == "__main__":
    import sys
    finished = threading.Event()
    def done(result):
        print(result.get("message", ""), flush=True)
        finished.set()
    connect(sys.argv[1], done)
    finished.wait(610)
