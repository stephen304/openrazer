# SPDX-License-Identifier: GPL-2.0-or-later

import unittest
from unittest.mock import Mock, mock_open, patch

from openrazer_daemon.dbus_services.dbus_methods.mamba import get_battery, is_charging
from openrazer_daemon.hardware.headsets import RazerKrakenV4


class BatteryTest(unittest.TestCase):
    def read_status(self, method, attribute, value):
        device = Mock()
        with patch('builtins.open', mock_open(read_data=f'{value}\n')):
            result = method(device)
        device.get_driver_path.assert_called_once_with(attribute)
        return result

    def test_kraken_v4_event_files(self):
        for name in ('V4_2.4_0000000000000000-event-if03',
                     'V4_2.4_0000000000000000-event-if05',
                     'V4_0000000000000000-event-if05'):
            with self.subTest(name=name):
                self.assertRegex('usb-MediaTek_Inc_Razer_Kraken_' + name, RazerKrakenV4.EVENT_FILE_REGEX)
        self.assertNotRegex('usb-Razer_Kraken_V4_Pro_0000-event-if05', RazerKrakenV4.EVENT_FILE_REGEX)

    def test_battery_percentage(self):
        # The client truncates the D-Bus double to a whole percentage.
        for raw, percent in ((-1, -1), (0, 0), (102, 40), (110, 43), (255, 100)):
            with self.subTest(raw=raw):
                self.assertEqual(int(self.read_status(get_battery, 'charge_level', raw)), percent)

    def test_kraken_v4_charging(self):
        # Only charge_level uses -1 when the headset is unavailable.
        for status, expected in ((0, False), (1, True)):
            with self.subTest(status=status):
                self.assertIs(self.read_status(is_charging, 'charge_status', status), expected)
