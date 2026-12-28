# Stands in for the report server while the Mac build tests sending: writes what
# arrives to a file and answers after two seconds.
import http.server
import sys
import time


class Handler(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        body = self.rfile.read(int(self.headers["content-length"]))
        with open(sys.argv[1], "wb") as out:
            out.write(f"POST {self.path}\n".encode() + body)
        time.sleep(2)
        self.send_response(200)
        self.end_headers()


http.server.HTTPServer(("127.0.0.1", 8765), Handler).serve_forever()
