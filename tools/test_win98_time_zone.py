#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Time zone names in original and updated Windows installations."""
import datetime
import struct
import unittest
from unittest.mock import patch

import win98_time_zone as zone


class InstalledZone(unittest.TestCase):
    def setUp(self):
        self.tree = {}
        hive = patch.object(zone.win98_c, 'path', return_value='SYSTEM.DAT')
        parser = patch('import_registry.parse', return_value={'tree': self.tree})
        self.addCleanup(hive.stop)
        self.addCleanup(parser.stop)
        hive.start()
        parser.start()

    def add(self, key, name, tzi=bytes(44)):
        self.tree[(zone.ZONES + '\\' + key).lower()] = (None, None, None, [
            ('Std', zone.REG_SZ, name), ('Dlt', zone.REG_SZ, b'Summer'), ('TZI', zone.REG_BINARY, tzi)])

    def test_updated_key_uses_installed_rules_and_names(self):
        rule = struct.pack('<iii8H8H', -60, 0, -60, 0, 10, 0, 5, 3, 0, 0, 0, 0, 3, 0, 5, 2, 0, 0, 0)
        self.add('W. Europe Standard Time', b'Winter', rule)
        for month, bias in ((1, -60), (7, -120)):
            rows = {k: v for k, _, v in zone.values('.', now=datetime.datetime(2001, month, 1))}
            self.assertEqual(rows['ActiveTimeBias'], struct.pack('<i', bias))
            self.assertEqual(rows['StandardName'].rstrip(b'\0'), b'Winter')
            self.assertEqual(rows['DaylightName'].rstrip(b'\0'), b'Summer')

    def test_exact_name_wins_even_if_malformed(self):
        self.add('W. Europe Standard Time', b'Updated')
        self.add('W. Europe', b'Original')
        self.assertEqual(zone.installed_zone('.')[0], b'Original')
        self.add('W. Europe', b'Original', b'short')
        with self.assertRaisesRegex(SystemExit, 'not 44'):
            zone.installed_zone('.')

    def test_incomplete_alias_takes_the_importers_unavailable_path(self):
        self.add('W. Europe Standard Time', b'Updated')
        entries = next(iter(self.tree.values()))[3]
        entries.pop()
        with self.assertRaisesRegex(SystemExit, 'TZI'):
            zone.installed_zone('.')
        entries.append(('TZI', zone.REG_SZ, bytes(44)))
        with self.assertRaisesRegex(SystemExit, 'TZI'):
            zone.installed_zone('.')

    def test_invalid_transition_or_bias_does_not_abort_import(self):
        rules = (struct.pack('<iii8H8H', -60, 0, -60, 0, 13, 0, 5, 3, 0, 0, 0, 0, 3, 0, 5, 2, 0, 0, 0),
                 struct.pack('<iii', 2147483647, 1, 0) + bytes(32))
        for rule in rules:
            with self.subTest(rule=rule):
                self.add('W. Europe Standard Time', b'Updated', rule)
                with self.assertRaisesRegex(SystemExit, 'TZI'):
                    zone.values('.')

    def test_no_guess_for_unrelated_zones(self):
        self.add('Other Standard Time', b'Other')
        for name in ('W. Europe', 'Other'):
            with self.assertRaisesRegex(SystemExit, 'no time zone'):
                zone.installed_zone('.', name)


if __name__ == '__main__':
    unittest.main()
