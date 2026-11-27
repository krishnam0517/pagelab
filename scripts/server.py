import email.parser
import email.policy
import json
import os
import subprocess
import urllib.parse
from http.server import BaseHTTPRequestHandler, HTTPServer

PORT = 8080

class PageLabAppServer(BaseHTTPRequestHandler):
    def _send_json(self, data, status=200):
        payload = json.dumps(data).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)

        if parsed.path in ("/", "/index.html"):
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.end_headers()
            with open("scripts/dashboard.html", "rb") as f:
                self.wfile.write(f.read())
            return

        if parsed.path == "/api/traces":
            os.makedirs("traces", exist_ok=True)
            files = [f for f in os.listdir("traces") if os.path.isfile(os.path.join("traces", f))]
            self._send_json({"traces": sorted(files)})
            return

        if parsed.path == "/api/download_csv":
            csv_path = "results/last_export.csv"
            if not os.path.exists(csv_path):
                self.send_response(404)
                self.end_headers()
                return
            self.send_response(200)
            self.send_header("Content-Type", "text/csv")
            self.send_header("Content-Disposition", 'attachment; filename="pagelab_report.csv"')
            self.end_headers()
            with open(csv_path, "rb") as f:
                self.wfile.write(f.read())
            return

        if parsed.path == "/api/run":
            qs = urllib.parse.parse_qs(parsed.query)
            mode       = qs.get("mode", ["belady"])[0]
            policy     = qs.get("policy", ["FIFO"])[0]
            frames     = qs.get("frames", ["3"])[0]
            tlb        = qs.get("tlb", ["2"])[0]
            page_size  = qs.get("page_size", ["4096"])[0]
            prefetch   = qs.get("prefetch", ["0"])[0] == "1"
            zram       = qs.get("zram", ["0"])[0]
            trace_file = qs.get("trace_file", [""])[0]
            custom_seq = qs.get("custom_seq", [""])[0]
            sample     = qs.get("sample", ["10"])[0]
            max_ent    = qs.get("max_entries", ["5000"])[0]

            os.makedirs("results", exist_ok=True)
            os.makedirs("traces", exist_ok=True)
            json_path = "results/app_step.json"
            csv_path  = "results/last_export.csv"

            src_args = []
            if mode == "custom" and custom_seq.strip():
                custom_path = "traces/custom_sandbox.trace"
                psize = int(page_size)
                with open(custom_path, "w") as cf:
                    for token in custom_seq.replace(",", " ").split():
                        if token.isdigit():
                            addr = int(token) * psize
                            cf.write(f"L {addr:08x},4\n")
                src_args = ["--trace", custom_path]
            elif mode == "file" and trace_file:
                src_args = ["--trace", os.path.join("traces", trace_file), "--sample", sample, "--max-entries", max_ent]
            else:
                src_args = ["--synthetic", "belady"]

            cmd_vis = [
                "./bin/pagelab", *src_args,
                "--page-size", page_size,
                "--frames", frames,
                "--tlb", tlb,
                "--zram", zram,
                "--policy", policy,
                "--visual-json", json_path
            ]
            if prefetch:
                cmd_vis.append("--prefetch")

            cmd_all = [
                "./bin/pagelab", *src_args,
                "--page-size", page_size,
                "--frames", frames,
                "--tlb", tlb,
                "--policy", "ALL",
                "--csv", csv_path
            ]

            try:
                subprocess.run(cmd_vis, check=True)
                subprocess.run(cmd_all, check=True)
            except subprocess.CalledProcessError as exc:
                self._send_json({"error": str(exc)}, 500)
                return

            with open(json_path, "r") as jf:
                vis_data = json.load(jf)

            compare_rows = []
            with open(csv_path, "r") as cf:
                headers = cf.readline().strip().split(",")
                for line in cf:
                    vals = line.strip().split(",")
                    if len(vals) == len(headers):
                        compare_rows.append(dict(zip(headers, vals)))

            self._send_json({"visual": vis_data, "comparison": compare_rows})
            return

        if parsed.path == "/api/sweep":
            qs = urllib.parse.parse_qs(parsed.query)
            f_min      = qs.get("f_min", ["2"])[0]
            f_max      = qs.get("f_max", ["16"])[0]
            f_step     = qs.get("f_step", ["2"])[0]
            tlb        = qs.get("tlb", ["4"])[0]
            mode       = qs.get("mode", ["belady"])[0]
            trace_file = qs.get("trace_file", [""])[0]

            os.makedirs("results", exist_ok=True)
            sweep_csv = "results/last_export.csv"
            src_args = ["--trace", os.path.join("traces", trace_file), "--sample", "10", "--max-entries", "10000"] if (mode == "file" and trace_file) else ["--synthetic", "belady"]

            cmd_sweep = [
                "./bin/pagelab", *src_args,
                "--tlb", tlb,
                "--policy", "ALL",
                "--sweep", f"{f_min}:{f_max}:{f_step}",
                "--csv", sweep_csv
            ]
            subprocess.run(cmd_sweep, check=True)

            rows = []
            with open(sweep_csv, "r") as cf:
                headers = cf.readline().strip().split(",")
                for line in cf:
                    vals = line.strip().split(",")
                    if len(vals) == len(headers):
                        rows.append(dict(zip(headers, vals)))

            self._send_json({"sweep": rows})
            return

        self.send_response(404)
        self.end_headers()

    def do_POST(self):
        if self.path == "/api/upload_trace":
            content_type = self.headers.get("Content-Type", "")
            content_length = int(self.headers.get("Content-Length", 0))
            body = self.rfile.read(content_length)

            raw_msg = f"Content-Type: {content_type}\r\n\r\n".encode("utf-8") + body
            msg = email.parser.BytesParser(policy=email.policy.default).parsebytes(raw_msg)

            if msg.is_multipart():
                for part in msg.iter_parts():
                    filename = part.get_filename()
                    if filename:
                        os.makedirs("traces", exist_ok=True)
                        safe_name = os.path.basename(filename)
                        dest = os.path.join("traces", safe_name)
                        with open(dest, "wb") as out:
                            out.write(part.get_payload(decode=True))
                        self._send_json({"uploaded": safe_name})
                        return

            self._send_json({"error": "No file selected"}, 400)

if __name__ == "__main__":
    if not os.path.exists("./bin/pagelab"):
        subprocess.run(["make", "all"], check=True)
    print(f"PageLab Software Suite active at http://localhost:{PORT}")
    HTTPServer(("0.0.0.0", PORT), PageLabAppServer).serve_forever()