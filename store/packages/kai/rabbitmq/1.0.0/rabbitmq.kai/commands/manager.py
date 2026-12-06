"""RabbitMQ management client for Kai (KIP), on top of the management HTTP API."""
import base64
import json
import os
import urllib.error
import urllib.request
from urllib.parse import quote, urlsplit

import kip

MAX_ROWS = 1000  # KIP table limit
SECTIONS = ["Overview", "Connections", "Channels", "Exchanges", "Queues", "Users", "Vhosts", "Policies"]
ADDABLE = {"Exchanges", "Queues", "Users", "Vhosts", "Policies"}


class ApiError(Exception):
    pass


class NoRedirect(urllib.request.HTTPRedirectHandler):
    # A redirect would carry the credentials to another address.
    def redirect_request(self, *args, **kwargs):
        return None


class Api:
    def __init__(self, url, user, password):
        parts = urlsplit(url)
        if parts.scheme not in ("http", "https") or not parts.netloc:
            raise ApiError("Use an http:// or https:// address")
        self.url = url.rstrip("/")
        self.auth = "Basic " + base64.b64encode(f"{user}:{password}".encode()).decode()
        self.opener = urllib.request.build_opener(NoRedirect)

    def call(self, method, path, body=None):
        request = urllib.request.Request(
            self.url + "/api/" + path, method=method,
            data=None if body is None else json.dumps(body).encode(),
            headers={"Authorization": self.auth, "Content-Type": "application/json"})
        try:
            with self.opener.open(request, timeout=15) as response:
                raw = response.read()
        except urllib.error.HTTPError as error:
            try:
                detail = json.loads(error.read())
                reason = detail.get("reason") or detail.get("error")
            except (ValueError, AttributeError):
                reason = error.reason
            raise ApiError(f"HTTP {error.code}: {reason}") from None
        except (OSError, ValueError) as error:
            raise ApiError(str(getattr(error, "reason", error))) from None
        try:
            return json.loads(raw) if raw else None
        except ValueError:
            raise ApiError("This address is not a RabbitMQ management API") from None


def enc(name):
    return quote(name, safe="")


def exchange_path(vhost, name):
    return f"exchanges/{enc(vhost)}/{enc(name or 'amq.default')}"


def queue_path(vhost, name):
    return f"queues/{enc(vhost)}/{enc(name)}"


def rate(item, key):
    value = (item.get("message_stats") or {}).get(key + "_details", {}).get("rate")
    return "" if value is None else f"{value:.1f}/s"


def yes(value):
    return "yes" if value else ""


def badge(text, good=("running",)):
    return {"text": text or "?", "tone": "success" if text in good else "neutral"}


def table(name, label, columns, rows, row_actions=None, **extra):
    field = {"name": name, "type": "table", "label": label, "row_key": "id", "searchable": True, "page_size": 10,
             "columns": [{"key": c[0], "label": c[1], **({"format": c[2]} if len(c) > 2 else {})} for c in columns],
             "rows": rows[:MAX_ROWS], "remember": False}
    if len(rows) > MAX_ROWS:
        field["description"] = f"Showing {MAX_ROWS} of {len(rows)}. Pick a virtual host to narrow down."
    if row_actions:
        field["row_actions"] = row_actions
    field.update(extra)
    return field


def action(id, label, icon, text=None):
    result = {"id": id, "label": label, "icon": icon}
    if text:
        result.update(danger=True, confirm={"text": text, "confirm_label": label, "cancel_label": "Keep"})
    return result


def parse_object(text, what):
    if not (text or "").strip():
        return {}
    try:
        value = json.loads(text)
    except ValueError:
        raise ApiError(f"{what}: invalid JSON") from None
    if not isinstance(value, dict):
        raise ApiError(f"{what}: use a JSON object")
    return value


def fenced(text):
    fence = "```"
    while fence in text:
        fence += "`"
    return f"{fence}\n{text}\n{fence}"


def form(fields, id, title, submit, run):
    """A form whose Submit calls run(values); API errors keep it open. Back returns None."""
    result = []

    def attempt(values):
        try:
            result.append(run(values))
        except ApiError as error:
            return {fields[0]["name"]: str(error)}
        return {}

    try:
        kip.prompt(fields, id=id, title=title, submit_label=submit, back=True, remember=False, validate=attempt)
    except kip.Back:
        return None
    return result[0]


class Manager:
    def __init__(self, api, vhost):
        self.api = api
        self.vhost = vhost  # "" = all
        self.section = "Overview"
        self.rows = {}

    def listing(self, resource):
        path = resource + ("/" + enc(self.vhost) if self.vhost else "")
        return self.api.call("GET", path) or []

    def remember(self, rows_and_items):
        """[(row, item)] -> rows carrying an opaque id that maps back to the API item."""
        self.rows = {}
        rows = []
        for index, (row, item) in enumerate(rows_and_items):
            key = str(index)
            self.rows[key] = item
            rows.append({"id": key, **row})
        return rows

    # --- sections ----------------------------------------------------------------------------------------------

    def section_field(self):
        return getattr(self, "list_" + self.section.lower())()

    def list_overview(self):
        data = self.api.call("GET", "overview")
        totals = data.get("queue_totals") or {}
        objects = data.get("object_totals") or {}
        values = [("Cluster", data.get("cluster_name")), ("RabbitMQ", data.get("rabbitmq_version")),
                  ("Erlang", data.get("erlang_version")),
                  ("Messages ready", totals.get("messages_ready", 0)),
                  ("Messages unacked", totals.get("messages_unacknowledged", 0)),
                  ("Publish rate", rate(data, "publish")), ("Deliver rate", rate(data, "deliver_get"))]
        values += [(key.capitalize(), objects.get(key, 0))
                   for key in ("connections", "channels", "exchanges", "queues", "consumers")]
        try:
            for node in self.api.call("GET", "nodes") or []:
                memory = node.get("mem_used", 0) / 1048576
                disk = node.get("disk_free", 0) / 1073741824
                state = "running" if node.get("running") else "down"
                values.append((node.get("name"), f"{state}, memory {memory:.0f} MiB, disk free {disk:.1f} GiB"))
        except ApiError:
            pass  # needs the monitoring tag
        rows = self.remember([({"key": k, "value": "" if v is None else str(v)}, None) for k, v in values])
        return table("item", "Overview", [("key", "Name"), ("value", "Value", "mono")], rows, page_size=30)

    def list_connections(self):
        rows = self.remember([({"name": c.get("name"), "user": c.get("user"), "vhost": c.get("vhost"),
                                "state": badge(c.get("state")), "channels": c.get("channels", 0)}, c)
                              for c in self.api.call("GET", "connections") or []
                              if not self.vhost or c.get("vhost") == self.vhost])
        return table("item", "Connections",
                     [("name", "Name", "mono"), ("user", "User"), ("vhost", "Vhost"), ("state", "State", "badge"),
                      ("channels", "Channels", "number")], rows,
                     [action("close", "Close", "x", "The client is disconnected.")])

    def list_channels(self):
        rows = self.remember([({"name": c.get("name"), "user": c.get("user"), "state": badge(c.get("state")),
                                "consumers": c.get("consumer_count", 0),
                                "unacked": c.get("messages_unacknowledged", 0),
                                "prefetch": c.get("prefetch_count", 0)}, c)
                              for c in self.api.call("GET", "channels") or []
                              if not self.vhost or c.get("vhost") == self.vhost])
        return table("item", "Channels",
                     [("name", "Channel", "mono"), ("user", "User"), ("state", "State", "badge"),
                      ("consumers", "Consumers", "number"), ("unacked", "Unacked", "number"),
                      ("prefetch", "Prefetch", "number")], rows)

    def list_exchanges(self):
        rows = self.remember([({"vhost": e.get("vhost"), "name": e.get("name") or "(AMQP default)",
                                "type": e.get("type"), "durable": yes(e.get("durable")),
                                "in": rate(e, "publish_in"), "out": rate(e, "publish_out")}, e)
                              for e in self.listing("exchanges")])
        for row in rows:
            name = self.rows[row["id"]].get("name", "")
            row["_actions"] = [] if not name or name.startswith("amq.") else ["delete"]
        return table("item", "Exchanges",
                     [("vhost", "Vhost"), ("name", "Name", "mono"), ("type", "Type", "badge"), ("durable", "Durable"),
                      ("in", "In", "number"), ("out", "Out", "number")], rows,
                     [action("delete", "Delete", "trash-2", "The exchange and its bindings are removed.")])

    def list_queues(self):
        rows = self.remember([({"vhost": q.get("vhost"), "name": q.get("name"), "type": q.get("type", "classic"),
                                "state": badge(q.get("state")), "ready": q.get("messages_ready", 0),
                                "unacked": q.get("messages_unacknowledged", 0), "total": q.get("messages", 0),
                                "consumers": q.get("consumers", 0)}, q) for q in self.listing("queues")])
        return table("item", "Queues",
                     [("vhost", "Vhost"), ("name", "Name", "mono"), ("type", "Type"), ("state", "State", "badge"),
                      ("ready", "Ready", "number"), ("unacked", "Unacked", "number"), ("total", "Total", "number"),
                      ("consumers", "Consumers", "number")], rows,
                     [action("purge", "Purge", "eraser", "All ready messages are discarded."),
                      action("delete", "Delete", "trash-2", "The queue and its messages are removed.")])

    def list_users(self):
        rows = self.remember([({"name": u.get("name"), "tags": ", ".join(u["tags"])
                                if isinstance(u.get("tags"), list) else u.get("tags", "")}, u)
                              for u in self.api.call("GET", "users") or []])
        return table("item", "Users", [("name", "Name", "mono"), ("tags", "Tags")], rows,
                     [action("delete", "Delete", "trash-2", "The user is removed.")])

    def list_vhosts(self):
        rows = self.remember([({"name": v.get("name"), "messages": v.get("messages", 0),
                                "description": v.get("description", "")}, v)
                              for v in self.api.call("GET", "vhosts") or []])
        return table("item", "Virtual hosts",
                     [("name", "Name", "mono"), ("messages", "Messages", "number"), ("description", "Description")],
                     rows, [action("delete", "Delete", "trash-2", "Everything inside the virtual host is removed.")])

    def list_policies(self):
        rows = self.remember([({"vhost": p.get("vhost"), "name": p.get("name"), "pattern": p.get("pattern"),
                                "apply": p.get("apply-to"), "definition": json.dumps(p.get("definition")),
                                "priority": p.get("priority", 0)}, p) for p in self.listing("policies")])
        return table("item", "Policies",
                     [("vhost", "Vhost"), ("name", "Name", "mono"), ("pattern", "Pattern", "mono"),
                      ("apply", "Apply to"), ("definition", "Definition", "mono"),
                      ("priority", "Priority", "number")], rows,
                     [action("delete", "Delete", "trash-2", "The policy is removed.")])

    def row_action(self, name, key, values):
        item = self.rows.get(key)
        if item is None:
            raise ApiError("Refresh the list")
        if name == "close":
            self.api.call("DELETE", "connections/" + enc(item["name"]))
        elif name == "purge":
            self.api.call("DELETE", queue_path(item["vhost"], item["name"]) + "/contents")
        elif self.section == "Exchanges":
            self.api.call("DELETE", exchange_path(item["vhost"], item["name"]))
        elif self.section == "Queues":
            self.api.call("DELETE", queue_path(item["vhost"], item["name"]))
        elif self.section == "Policies":
            self.api.call("DELETE", f"policies/{enc(item['vhost'])}/{enc(item['name'])}")
        else:  # Users, Vhosts
            self.api.call("DELETE", f"{self.section.lower()}/{enc(item['name'])}")
        kip.patch("main", fields=[self.section_field()])
        return "Done."

    # --- main screen -------------------------------------------------------------------------------------------

    def main_loop(self):
        while True:
            try:
                listing = self.section_field()
            except ApiError as error:
                self.rows = {}
                listing = table("item", self.section, [("error", "Error")], [{"id": "-", "error": str(error)}])
            fields = [
                {"name": "section", "type": "select", "label": "Section", "options": SECTIONS,
                 "default": self.section, "watch": True, "remember": False},
                listing,
                {"name": "do", "type": "select", "style": "segmented", "label": "Action", "default": "Open",
                 "options": ["Open", "Add new", "Refresh", "Export definitions"], "remember": False},
            ]
            values = kip.prompt(fields, id="main", title="RabbitMQ — " + (self.vhost or "all virtual hosts"),
                                submit_label="Go", remember=False, on_change=self.change_section,
                                on_row_action=self.row_action, validate=self.validate_main)
            try:
                if values["do"] == "Add new":
                    getattr(self, "add_" + self.section.lower())()
                elif values["do"] == "Export definitions":
                    self.export_definitions()
                elif values["do"] == "Open":
                    self.open(self.rows[values["item"]])
            except ApiError as error:
                kip.message(str(error), "error")

    def change_section(self, field, values):
        self.section = values.get("section") or self.section
        try:
            return [self.section_field()]
        except ApiError as error:
            self.rows = {}
            return [table("item", self.section, [("error", "Error")], [{"id": "-", "error": str(error)}])]

    def validate_main(self, values):
        do = values.get("do")
        if do == "Add new" and self.section not in ADDABLE:
            return {"do": "Nothing to add here"}
        if do == "Open":
            if self.section not in ("Exchanges", "Queues", "Users", "Connections", "Channels"):
                return {"do": "Nothing to open here"}
            if self.rows.get(values.get("item")) is None:
                return {"item": "Select a row"}
        return {}

    def open(self, item):
        if self.section == "Queues":
            self.queue_screen(item["vhost"], item["name"])
        elif self.section == "Exchanges":
            self.exchange_screen(item["vhost"], item["name"])
        elif self.section == "Users":
            self.user_screen(item["name"])
        else:
            self.details(item)

    # --- details -----------------------------------------------------------------------------------------------

    def properties(self, item):
        rows = [{"id": str(i), "key": k, "value": json.dumps(v) if isinstance(v, (dict, list)) else str(v)}
                for i, (k, v) in enumerate(sorted(item.items()))]
        return table("properties", "Details", [("key", "Name"), ("value", "Value", "mono")], rows)

    def details(self, item):
        try:
            kip.prompt([self.properties(item)], id="details", title=item.get("name", ""), submit_label="Close",
                       back=True, remember=False)
        except kip.Back:
            pass

    def screen(self, id, title, build, chips, on_chip, on_row_action=None, submit="Close"):
        """A detail screen that stays until Back or Submit; returns the values on Submit."""
        try:
            return kip.prompt(build(), id=id, title=title, chips=chips, on_chip=on_chip,
                              on_row_action=on_row_action, submit_label=submit, back=True, remember=False)
        except kip.Back:
            return None

    def bindings_field(self, bindings, removable):
        self.bindings = {str(i): b for i, b in enumerate(bindings)}
        rows = [{"id": key, "from": b.get("source") or "(AMQP default)", "to": b.get("destination"),
                 "kind": b.get("destination_type"), "key": b.get("routing_key"),
                 "_actions": ["unbind"] if removable and b.get("source") else []}
                for key, b in self.bindings.items()]
        return table("bindings", "Bindings",
                     [("from", "From", "mono"), ("to", "To", "mono"), ("kind", "Type"), ("key", "Routing key", "mono")],
                     rows, [action("unbind", "Unbind", "unlink", "The binding is removed.")])

    def queue_screen(self, vhost, name):
        path = queue_path(vhost, name)

        def bindings():
            return self.bindings_field(self.api.call("GET", path + "/bindings") or [], True)

        def build():
            return [self.properties(self.api.call("GET", path)), bindings(),
                    {"name": "count", "type": "number", "label": "Messages to get", "default": 1, "min": 1, "max": 50},
                    {"name": "ack", "type": "select", "label": "Ack mode", "default": "Nack, requeue",
                     "options": ["Nack, requeue", "Ack (removes)"]},
                    {"name": "payload", "type": "textarea", "label": "Payload to publish"},
                    {"name": "exchange", "type": "text", "label": "Bind from exchange"},
                    {"name": "routing_key", "type": "text", "label": "Binding routing key"}]

        def on_chip(chip, values):
            if chip == "get":
                requeue = values.get("ack") != "Ack (removes)"
                messages = self.api.call("POST", path + "/get", {
                    "count": int(values.get("count") or 1), "encoding": "auto", "truncate": 20000,
                    "ackmode": "ack_requeue_true" if requeue else "ack_requeue_false"})
                if not messages:
                    return "The queue is empty."
                text = "\n\n".join(
                    f"**{i + 1}.** routing key `{m.get('routing_key')}`, {m.get('payload_bytes')} bytes, "
                    f"{m.get('payload_encoding')}, redelivered: {m.get('redelivered')}\n\n"
                    + fenced(m.get("payload", "")) for i, m in enumerate(messages))
                return {"title": f"{len(messages)} message(s)", "text": text[:60000]}
            if chip == "publish":
                return self.publish(vhost, "", name, values.get("payload") or "")
            if chip == "bind":
                source = (values.get("exchange") or "").strip()
                if not source:
                    raise ApiError("Type the exchange name")
                self.api.call("POST", f"bindings/{enc(vhost)}/e/{enc(source)}/q/{enc(name)}",
                              {"routing_key": values.get("routing_key") or "", "arguments": {}})
                kip.patch("queue", fields=[bindings()])
                return "Bound."
            self.api.call("DELETE", path + "/contents")
            return "Purged."

        def unbind(chip, key, values):
            b = self.bindings[key]
            self.api.call("DELETE", f"bindings/{enc(vhost)}/e/{enc(b['source'])}/q/{enc(name)}/"
                                    f"{enc(b['properties_key'])}")
            kip.patch("queue", fields=[bindings()])
            return "Unbound."

        chips = [{"id": "get", "label": "Get messages", "icon": "download"},
                 {"id": "publish", "label": "Publish", "icon": "send", "requires": ["payload"]},
                 {"id": "bind", "label": "Bind", "icon": "link", "requires": ["exchange"]},
                 {"id": "purge", "label": "Purge", "icon": "eraser", "danger": True,
                  "confirm": {"text": "All ready messages are discarded."}}]
        self.screen("queue", "Queue " + name, build, chips, on_chip, unbind)

    def publish(self, vhost, exchange, routing_key, payload, properties=None):
        result = self.api.call("POST", exchange_path(vhost, exchange) + "/publish", {
            "routing_key": routing_key, "payload": payload, "payload_encoding": "string",
            "properties": properties or {}})
        if not result.get("routed"):
            raise ApiError("Published, but not routed to any queue")
        return "Published."

    def exchange_screen(self, vhost, name):
        path = exchange_path(vhost, name)

        def build():
            bound = self.api.call("GET", path + "/bindings/source") if name else []
            return [self.properties(self.api.call("GET", path)), self.bindings_field(bound or [], False),
                    {"name": "routing_key", "type": "text", "label": "Routing key"},
                    {"name": "payload", "type": "textarea", "label": "Payload"},
                    {"name": "properties_json", "type": "textarea", "label": "Properties (JSON)",
                     "placeholder": '{"delivery_mode": 2}'}]

        def on_chip(chip, values):
            return self.publish(vhost, name, values.get("routing_key") or "", values.get("payload") or "",
                                parse_object(values.get("properties_json"), "Properties"))

        self.screen("exchange", "Exchange " + (name or "(AMQP default)"), build,
                    [{"id": "publish", "label": "Publish message", "icon": "send"}], on_chip)

    def user_screen(self, user):
        def permissions():
            self.permissions = {str(i): p for i, p in
                                enumerate(self.api.call("GET", f"users/{enc(user)}/permissions") or [])}
            rows = [{"id": key, **{k: p.get(k) for k in ("vhost", "configure", "write", "read")}}
                    for key, p in self.permissions.items()]
            return table("permissions", "Permissions",
                         [("vhost", "Vhost"), ("configure", "Configure", "mono"), ("write", "Write", "mono"),
                          ("read", "Read", "mono")], rows,
                         [action("clear", "Clear", "trash-2", "The user loses access to this virtual host.")])

        def build():
            return [permissions(),
                    {"name": "vhost", "type": "select", "label": "Virtual host", "options": self.vhost_names()},
                    {"name": "configure", "type": "text", "label": "Configure", "default": ".*"},
                    {"name": "write", "type": "text", "label": "Write", "default": ".*"},
                    {"name": "read", "type": "text", "label": "Read", "default": ".*"}]

        def on_chip(chip, values):
            self.api.call("PUT", f"permissions/{enc(values['vhost'])}/{enc(user)}",
                          {k: values.get(k) or "" for k in ("configure", "write", "read")})
            kip.patch("user", fields=[permissions()])
            return "Permissions set."

        def clear(chip, key, values):
            self.api.call("DELETE", f"permissions/{enc(self.permissions[key]['vhost'])}/{enc(user)}")
            kip.patch("user", fields=[permissions()])
            return "Cleared."

        self.screen("user", "User " + user, build,
                    [{"id": "set", "label": "Set permission", "icon": "check", "requires": ["vhost"]}],
                    on_chip, clear)

    # --- add ---------------------------------------------------------------------------------------------------

    def vhost_names(self):
        try:
            names = [v["name"] for v in self.api.call("GET", "vhosts") or []]
        except ApiError:
            names = []
        return names or [self.vhost or "/"]

    def vhost_field(self):
        names = self.vhost_names()
        default = self.vhost or ("/" if "/" in names else names[0])
        return {"name": "vhost", "type": "select", "label": "Virtual host", "options": names, "default": default}

    @staticmethod
    def required(name, label, **extra):
        return {"name": name, "type": "text", "label": label, "required": True, **extra}

    def add_queues(self):
        def run(v):
            arguments = parse_object(v.get("arguments"), "Arguments")
            if v["type"] != "classic":
                arguments["x-queue-type"] = v["type"]
            self.api.call("PUT", queue_path(v["vhost"], v["name"]), {
                "durable": v["options"]["durable"], "auto_delete": v["options"]["auto_delete"],
                "arguments": arguments})

        form([self.required("name", "Name"), self.vhost_field(),
              {"name": "type", "type": "select", "label": "Type", "default": "classic",
               "options": ["classic", "quorum", "stream"]},
              {"name": "options", "type": "flags", "label": "Options", "options": [
                  {"name": "durable", "label": "Durable", "default": True},
                  {"name": "auto_delete", "label": "Auto delete", "default": False}]},
              {"name": "arguments", "type": "textarea", "label": "Arguments (JSON)",
               "placeholder": '{"x-message-ttl": 60000}'}],
             "add", "Add queue", "Add queue", run)

    def add_exchanges(self):
        def run(v):
            self.api.call("PUT", exchange_path(v["vhost"], v["name"]), {
                "type": v["type"], "durable": v["options"]["durable"], "auto_delete": v["options"]["auto_delete"],
                "internal": v["options"]["internal"], "arguments": parse_object(v.get("arguments"), "Arguments")})

        form([self.required("name", "Name"), self.vhost_field(),
              {"name": "type", "type": "select", "label": "Type", "default": "direct",
               "options": ["direct", "fanout", "topic", "headers"]},
              {"name": "options", "type": "flags", "label": "Options", "options": [
                  {"name": "durable", "label": "Durable", "default": True},
                  {"name": "auto_delete", "label": "Auto delete", "default": False},
                  {"name": "internal", "label": "Internal", "default": False}]},
              {"name": "arguments", "type": "textarea", "label": "Arguments (JSON)"}],
             "add", "Add exchange", "Add exchange", run)

    def add_users(self):
        def run(v):
            # PUT would silently overwrite an existing user.
            if any(u.get("name") == v["name"] for u in self.api.call("GET", "users") or []):
                raise ApiError("This user already exists")
            self.api.call("PUT", "users/" + enc(v["name"]), {"password": v["password"], "tags": v["tags"]})

        form([self.required("name", "Name"),
              {"name": "password", "type": "secret", "label": "Password", "required": True},
              {"name": "tags", "type": "text", "label": "Tags", "placeholder": "administrator, monitoring"}],
             "add", "Add user", "Add user", run)

    def add_vhosts(self):
        def run(v):
            if v["name"] in self.vhost_names():
                raise ApiError("This virtual host already exists")
            self.api.call("PUT", "vhosts/" + enc(v["name"]), {"description": v.get("description") or ""})

        form([self.required("name", "Name"), {"name": "description", "type": "text", "label": "Description"}],
             "add", "Add virtual host", "Add", run)

    def add_policies(self):
        def run(v):
            definition = parse_object(v.get("definition"), "Definition")
            self.api.call("PUT", f"policies/{enc(v['vhost'])}/{enc(v['name'])}", {
                "pattern": v["pattern"], "definition": definition, "apply-to": v["apply"],
                "priority": int(v.get("priority") or 0)})

        form([self.required("name", "Name"), self.vhost_field(), self.required("pattern", "Pattern"),
              {"name": "apply", "type": "select", "label": "Apply to", "default": "all",
               "options": ["all", "queues", "exchanges"]},
              self.required("definition", "Definition (JSON)", placeholder='{"max-length": 1000}'),
              {"name": "priority", "type": "number", "label": "Priority", "default": 0}],
             "add", "Add or update policy", "Save", run)

    def export_definitions(self):
        def run(v):
            data = self.api.call("GET", "definitions")
            path = os.path.join(os.path.expanduser(v["folder"]), "rabbitmq-definitions.json")
            try:
                # Password hashes: owner only, and never over an existing file.
                handle = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
                with os.fdopen(handle, "w", encoding="utf-8") as out:
                    json.dump(data, out, indent=2)
            except OSError as error:
                raise ApiError(f"{path}: {error.strerror}") from None
            return path

        path = form([{"name": "folder", "type": "folderpick", "label": "Folder", "required": True}],
                    "export", "Export definitions", "Export", run)
        if path:
            kip.message("Saved " + path, "success")


def connect():
    saved_password = os.environ.get("RABBITMQ_PASSWORD", "")
    result = []

    def attempt(values):
        try:
            api = Api(values["url"].strip(), values["user"],
                      values.get("password") or saved_password or ("guest" if values["user"] == "guest" else ""))
            api.call("GET", "whoami")
        except ApiError as error:
            return {"url": str(error)}
        result.append(Manager(api, (values.get("vhost") or "").strip()))
        return {}

    kip.prompt([
        {"name": "url", "type": "text", "label": "Management URL", "required": True,
         "default": os.environ.get("RABBITMQ_URL") or "http://localhost:15672"},
        {"name": "user", "type": "text", "label": "User", "required": True,
         "default": os.environ.get("RABBITMQ_USER") or "guest"},
        {"name": "password", "type": "secret", "label": "Password",
         "placeholder": "RABBITMQ_PASSWORD" if saved_password else ""},
        {"name": "vhost", "type": "text", "label": "Virtual host", "placeholder": "All"},
    ], id="connect", title="RabbitMQ", submit_label="Connect", validate=attempt)
    return result[-1]


connect().main_loop()
