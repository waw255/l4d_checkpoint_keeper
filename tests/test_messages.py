"""Check player-message template coverage and named fields."""
import ast
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]
MODULES = ROOT / "src/modules"


def read_keyvalues_strings(path):
    root = path.read_text(encoding="utf-8-sig")
    entries = re.findall(r'^\s*"([^"]+)"\s+"((?:\\.|[^"\\])*)"\s*$', root, re.M)
    return root, dict(entries), [key for key, _ in entries]


def sourcepawn_strings(expression):
    literals = re.findall(r'"(?:\\.|[^"\\])*"', expression, re.S)
    output = []
    for literal in literals:
        try:
            value = ast.literal_eval(literal)
        except (SyntaxError, ValueError):
            continue
        if isinstance(value, str):
            output.append(value)
    return output


def split_call_arguments(text, opening_paren):
    arguments = []
    start = opening_paren + 1
    depth = 1
    in_string = False
    escaped = False
    index = start
    while index < len(text) and depth:
        char = text[index]
        if in_string:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == '"':
                in_string = False
        elif char == '"':
            in_string = True
        elif char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
            if depth == 0:
                arguments.append(text[start:index].strip())
                break
        elif char == "," and depth == 1:
            arguments.append(text[start:index].strip())
            start = index + 1
        index += 1
    return arguments


def named_message_schemas(source):
    schemas = {}
    call_pattern = re.compile(r"\b(FormatKeeperMessage|SendKeeperMessage|SetKeeperMenuTitle)\s*\(")
    for match in call_pattern.finditer(source):
        arguments = split_call_arguments(source, match.end() - 1)
        key_index = 1 if match.group(1) == "SetKeeperMenuTitle" else 2
        if len(arguments) <= key_index + 1:
            continue
        keys = sourcepawn_strings(arguments[key_index])
        fallbacks = sourcepawn_strings(arguments[key_index + 1])
        fields = set()
        for fallback in fallbacks:
            fields.update(re.findall(r"\{([a-zA-Z0-9_]+):%[^}]+\}", fallback))
        for key in keys:
            if re.match(r"^(menu|chat|command|vote|messages|save\.reject)\.", key):
                schemas.setdefault(key, set()).update(fields)
    return schemas


class MessageTemplateTests(unittest.TestCase):
    def setUp(self):
        self.text, self.templates, entries = read_keyvalues_strings(ROOT / "configs/cpk_messages.cfg")
        self.entry_keys = entries
        self.source = "\n".join(path.read_text(encoding="utf-8") for path in MODULES.glob("*.inc"))

    def test_keyvalues_root_and_unique_keys(self):
        self.assertIn('"CPKMessages"', self.text)
        self.assertEqual(len(self.entry_keys), len(set(self.entry_keys)))
        self.assertGreater(len(self.templates), 150)

    def test_default_prefix_matches_test_server_messages(self):
        self.assertEqual(self.templates["prefix"], "{olive}[存档]{green}")

    def test_all_plugin_message_keys_have_templates(self):
        referenced = set(re.findall(
            r'"((?:menu|chat|command|vote|messages|save\.reject)\.[a-z0-9_.]+)"',
            self.source))
        self.assertEqual(referenced - self.templates.keys(), set())

    def test_debug_diagnostics_are_not_configurable(self):
        self.assertFalse(any(key.startswith("debug_") for key in self.templates))
        self.assertNotIn('"chat.debug.wrapper"', self.text)
        self.assertNotIn('"debug_prefix"', self.text)

    def test_chat_delivery_uses_source_mod_color_parser(self):
        plugin = (ROOT / "src/l4d_checkpoint_keeper.sp").read_text(encoding="utf-8")
        self.assertIn("#include <colors>", plugin)
        self.assertIn('CPrintToChat(client, "%s", message)', self.source)
        self.assertIn('CPrintToChatAll("%s", message)', self.source)

    def test_save_acknowledgement_is_not_suppressed_by_debug_mode(self):
        checkpoints = (MODULES / "checkpoints.inc").read_text(encoding="utf-8")
        self.assertNotIn("requesterId > 0 && !g_CvarDebug.BoolValue", checkpoints)

    def test_config_uses_named_fields_and_all_names_match_call_sites(self):
        self.assertNotRegex(self.text, r"%[sdN]")
        reserved = {"prefix", "default", "green", "olive"}
        for key, schema in named_message_schemas(self.source).items():
            configured_fields = set(re.findall(r"\{([a-zA-Z0-9_]+)\}", self.templates[key]))
            self.assertFalse(configured_fields - reserved - schema, key)

    def test_chat_color_markers_are_documented_and_resolved(self):
        markers = ("default", "green", "olive")
        for marker in markers:
            self.assertIn('"{' + marker + '}"', self.source)
            self.assertIn("{" + marker + "}", self.text)
            self.assertIn("{" + marker + "}", (ROOT / "docs/配置参考.md").read_text(encoding="utf-8"))
        public_docs = [ROOT / "README.md", ROOT / "docs/配置参考.md", ROOT / "configs/cpk_messages.cfg"]
        unsupported = ("darkred", "lime", "lightred", "grey", "orange", "red", "blue", "lightgreen")
        for path in public_docs:
            content = path.read_text(encoding="utf-8")
            for marker in unsupported:
                self.assertNotIn("{" + marker + "}", content, f"unsupported color in {path.name}")

    def test_chat_colors_are_normalized_and_menu_markers_are_removed(self):
        self.assertIn('"{default}", "{darkred}", "{green}"', self.source)
        self.assertIn('"\\x01", "\\x01", "\\x04"', self.source)
        self.assertIn('"{default}", "{darkred}", "{green}", "{lightgreen}"', self.source)
        self.assertIn('ReplaceString(text, maxlength, colorTokens[i], "", false)', self.source)
        self.assertIn("StripKeeperColorMarkers(title, sizeof(title))", self.source)

    def test_numeric_chat_placeholders_are_olive_and_reset_to_green(self):
        expected = {
            "chat.save.success": ("match_id", "sequence"),
            "save.reject.min_players": ("player_count", "required_count"),
            "chat.save.match_info": ("player_count",),
            "chat.restore.selected": ("chapter", "sequence"),
            "chat.restore.player_data_failed": ("sequence",),
            "chat.restore.success": ("match_id", "sequence"),
            "chat.restore.checkpoint_deleted": ("sequence",),
            "chat.restore.match_deleted": ("match_id",),
            "chat.protection.lock_started": ("seconds",),
            "chat.protection.safezone_started": ("seconds",),
            "chat.protection.countdown": ("seconds",),
            "chat.rescue.restarted": ("count",),
            "chat.vote.failed_counts": ("yes_count", "player_count"),
            "command.rescue.cooldown": ("seconds",),
            "command.world.preview": ("available_count", "consumed_count", "limit", "restore_enabled"),
            "messages.reload_success": ("count",),
        }
        for key, fields in expected.items():
            template = self.templates[key]
            for field in fields:
                self.assertRegex(template, r"\{olive\}#?\{" + re.escape(field) + r"\}\{green\}", key)
        self.assertIn('StrContains(key, "save.reject.", false) != 0', self.source)

    def test_source_fallback_messages_have_no_color_markers(self):
        for path in MODULES.glob("*.inc"):
            source = path.read_text(encoding="utf-8")
            call_pattern = re.compile(r"\b(FormatKeeperMessage|SendKeeperMessage|SetKeeperMenuTitle|AddKeeperMenuItem)\s*\(")
            for match in call_pattern.finditer(source):
                arguments = split_call_arguments(source, match.end() - 1)
                key_index = 1 if match.group(1) == "SetKeeperMenuTitle" else 2 if match.group(1) in ("FormatKeeperMessage", "SendKeeperMessage") else 2
                fallback_index = key_index + 1
                if len(arguments) <= fallback_index:
                    continue
                for fallback in sourcepawn_strings(arguments[fallback_index]):
                    self.assertNotRegex(fallback, r"\{(?:default|green|olive|darkred|lime|lightred|grey|orange)\}", str(path))

    def test_template_signature_validation_is_cached(self):
        self.assertIn("g_KeeperValidatedTemplateResults", self.source)
        self.assertIn("g_KeeperValidatedTemplateResults.GetValue(key, validationResult)", self.source)


if __name__ == "__main__":
    unittest.main()
