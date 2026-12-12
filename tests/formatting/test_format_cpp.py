"""Exercise formatter scope in disposable Git repos, never the real worktree."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

SOURCE = Path(__file__).resolve().parents[2]


class FormatScopeTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name).resolve()
        for path in ['tools/format_cpp.py', 'tools/requirements-format.txt', '.clang-format', '.clang-format-ignore']:
            target = self.root / path
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(SOURCE / path, target)
        (self.root / '.venv-format').symlink_to(SOURCE / '.venv-format', target_is_directory=True)
        self.git('init', '-q')
        self.git('config', 'user.name', 'Formatter Test')
        self.git('config', 'user.email', 'formatter@example.invalid')
        self.write('.gitignore', '.venv-format/\n')
        self.original = 'int untouched( ){return 1;}\n'
        self.legacy = self.original + '\n' * 8 + 'int edited( ){return 2;}\n'
        self.write('src/legacy.cpp', self.legacy)
        self.write('src/never.cpp', self.original)
        self.write('src/liveui.h', 'int generated( ){return 1;}\n')
        self.write('lib/vendor/a.h', 'int vendor( ){return 1;}\n')
        self.git('add', '.')
        self.git('commit', '-qm', 'Fixture baseline')
        self.base = self.git('rev-parse', 'HEAD').decode().strip()

    def write(self, name, content):
        target = self.root / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(content)

    def git(self, *args):
        return subprocess.check_output(['git', *args], cwd=self.root, stderr=subprocess.PIPE)

    def format(self, *args):
        return subprocess.run([sys.executable, 'tools/format_cpp.py', *args], cwd=self.root,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

    def make_edits(self):
        self.write('src/legacy.cpp', self.legacy.replace('return 2', 'return 3'))
        self.write('src/liveui.h', 'int generated( ){return 2;}\n')
        self.write('lib/vendor/a.h', 'int vendor( ){return 2;}\n')
        self.write('games/space game/new.cpp', 'int fresh( ){return 4;}\n')

    def test_changed_lines_untracked_spaces_ignores_and_index(self):
        self.make_edits()
        self.git('add', 'src/legacy.cpp')
        index_before = self.git('diff', '--cached', '--binary')
        before = {name: (self.root / name).read_bytes() for name in
                  ['src/legacy.cpp', 'src/never.cpp', 'src/liveui.h', 'lib/vendor/a.h', 'games/space game/new.cpp']}
        check = self.format('--check')
        self.assertEqual(check.returncode, 1, check.stdout + check.stderr)
        for name, data in before.items():
            self.assertEqual((self.root / name).read_bytes(), data, name)
        result = self.format()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertTrue((self.root / 'src/legacy.cpp').read_text().startswith(self.original))
        self.assertIn('return 3;', (self.root / 'src/legacy.cpp').read_text())
        self.assertIn('\n  return 4;\n', (self.root / 'games/space game/new.cpp').read_text())
        for name in ['src/never.cpp', 'src/liveui.h', 'lib/vendor/a.h']:
            self.assertEqual((self.root / name).read_bytes(), before[name], name)
        self.assertEqual(self.git('diff', '--cached', '--binary'), index_before)
        check = self.format('--check')
        self.assertEqual(check.returncode, 0, check.stdout + check.stderr)

    def test_committed_branch_changes_are_scoped_to_merge_base(self):
        self.make_edits()
        self.git('add', '.')
        self.git('commit', '-qm', 'Fixture feature')
        self.assertEqual(self.format('--check').returncode, 0)
        self.assertEqual(self.format('--check', '--base', self.base).returncode, 1)
        result = self.format('--base', self.base)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        check = self.format('--check', '--base', self.base)
        self.assertEqual(check.returncode, 0, check.stdout + check.stderr)
        self.assertEqual((self.root / 'src/never.cpp').read_text(), self.original)
        self.assertEqual((self.root / 'src/liveui.h').read_text(), 'int generated( ){return 2;}\n')

    def test_whole_file_requires_paths_and_still_protects_generated_files(self):
        self.assertEqual(self.format('--whole-file').returncode, 2)
        result = self.format('--whole-file', 'src/never.cpp', 'src/liveui.h')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('\n  return 1;\n', (self.root / 'src/never.cpp').read_text())
        self.assertEqual((self.root / 'src/liveui.h').read_text(), 'int generated( ){return 1;}\n')

    def test_outside_files_and_symlinks_are_not_formatted(self):
        outside = self.root.parent / (self.root.name + '-outside.cpp')
        outside.write_text(self.original)
        self.addCleanup(outside.unlink)
        self.assertEqual(self.format('--whole-file', str(outside)).returncode, 2)
        (self.root / 'link.cpp').symlink_to(outside)
        self.assertEqual(self.format('--whole-file', 'link.cpp').returncode, 2)
        self.assertEqual(outside.read_text(), self.original)


if __name__ == '__main__':
    unittest.main()
