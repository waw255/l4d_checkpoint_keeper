"""Check the distributed SourceMod config against the registered ConVars."""
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]


class ConfigTests(unittest.TestCase):
    def setUp(self):
        self.source = (ROOT / 'src/modules/config.inc').read_text(encoding='utf-8')
        self.cfg = (ROOT / 'configs/l4d_checkpoint_keeper.cfg').read_text(encoding='utf-8-sig')
        self.settings = re.findall(r'^(lck_\w+) "([^"]*)"$', self.cfg, re.M)

    def test_defaults(self):
        registered = [
            item for item in re.findall(r'CreateConVar\("(lck_\w+)", "([^"]*)"', self.source)
            if not item[0].startswith("lck_internal_")
        ]
        self.assertTrue(registered)
        self.assertEqual(len(dict(registered)), len(registered))
        self.assertCountEqual(registered, self.settings)
        for key, default in self.settings:
            block = self.cfg.split('\n' + key + ' "')[0].split('\n\n')[-1]
            self.assertIn(f'// -\n// Default: "{default}"', block, key)
            for line in block.splitlines():
                if line.startswith(('// Default:', '// Minimum:', '// Maximum:')):
                    continue
                self.assertTrue(line.startswith('// '), key)
                self.assertNotRegex(line, r'[?,.]', key)
            for bound in re.findall(r'// (?:Minimum|Maximum): "([^"]+)"', block):
                self.assertRegex(bound, r'^\d+$', key)

    def test_reference_matches_config(self):
        reference = (ROOT / 'docs/配置参考.md').read_text(encoding='utf-8')
        rows = [
            (key, value.replace(r'\|', '|'))
            for key, value in re.findall(r'^\| `(lck_\w+)` \| `([^`]*)` \|', reference, re.M)
        ]
        self.assertCountEqual(rows, self.settings)

    def test_key_syntax(self):
        for line in self.cfg.splitlines():
            if line and not line.startswith('//'):
                self.assertRegex(line, r'^lck_[a-z0-9_]+ "[^"]*"$')

    def test_limits_and_retired_keys(self):
        keys = dict(self.settings)
        self.assertEqual(keys["lck_match_limit"], "70")
        self.assertEqual(keys["lck_archive_strategy"], "3")
        self.assertEqual(keys["lck_archive_limit"], "4")
        self.assertEqual(keys["lck_vote_mode"], "native")
        self.assertEqual(keys["lck_zombie_limit"], "128")
        self.assertEqual(keys["lck_special_zombie_limit"], "16")
        self.assertEqual(keys["lck_world_progress_limit"], "512")
        self.assertIn('// Minimum: "256"\n// Maximum: "1000000"\nlck_world_progress_limit', self.cfg)
        for key in ("lck_match_limit", "lck_point_limit", "lck_zombie_limit"):
            self.assertIn('// Maximum: "4294967295"\n' + key, self.cfg)
        for key in ("lck_point_interval", "lck_vote_duration", "lck_rescue_vote_cooldown",
                    "lck_snapshot_cooldown_seconds"):
            self.assertIn('// Maximum: "32767"\n' + key, self.cfg)
        for key in ("lck_snapshot_seconds", "lck_zero_old_landing", "lck_entity_limit",
                    "lck_recent_window_seconds", "lck_old_snapshot_seconds", "lck_archive_sample"):
            self.assertNotIn(key, keys)


if __name__ == '__main__':
    unittest.main()
