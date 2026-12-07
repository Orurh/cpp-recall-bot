import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import MagicMock, patch

spec = importlib.util.spec_from_file_location('maintenance', Path(__file__).parents[1] / 'scripts/beta_maintenance.py')
maintenance = importlib.util.module_from_spec(spec)
spec.loader.exec_module(maintenance)


class MonitoringTest(unittest.TestCase):
    def test_disk_alert_uses_strict_512_mib_free_threshold(self):
        mib = 1024**2
        message = 'Критически мало места: свободно 511 МиБ, порог 512 МиБ'
        for free, expected in ((1004 * mib, []), (512 * mib, []), (512 * mib - 1, [message])):
            with self.subTest(free=free), tempfile.TemporaryDirectory() as root:
                args = MagicMock()
                args.state_dir = Path(root) / 'state'
                args.backup_dir = Path(root) / 'backups'
                monitor = maintenance.Monitor(args)
                metrics = {'uptime_seconds': 0, 'telegram_last_success': 0,
                           'started_at': 1, 'http_requests': 10, 'http_server_errors': 0,
                           'pool_available': 1}
                with patch.object(monitor, 'container', return_value={'State': {'Running': True}}), \
                        patch.object(monitor, 'local_request', side_effect=[
                            {'alive': True}, {'ready': True}, {'technical': metrics}] * 3), \
                        patch.object(monitor, 'backup_issues', return_value=[]), \
                        patch.object(monitor, 'credentials', return_value={}), \
                        patch.object(monitor, 'publish') as publish, \
                        patch.object(monitor, 'send') as send, \
                        patch.object(maintenance.shutil, 'disk_usage',
                                     return_value=MagicMock(total=100 * 1024 * mib, free=free)) as usage:
                    for _ in range(3):
                        monitor.check()
                        publish.assert_called_with(expected)
                    self.assertEqual(usage.call_count, 3)
                    usage.assert_called_with(args.backup_dir.parent)
                    if expected:
                        send.assert_called_once_with('C++ Recall: \n' + message)
                    else:
                        send.assert_not_called()

    def test_tls_connect_host_is_separate_from_verified_certificate_name(self):
        for host in ('127.0.0.1', 'miniapp.example.invalid'):
            with self.subTest(host=host):
                context = MagicMock()
                context.wrap_socket.return_value.__enter__.return_value.getpeercert.return_value = {
                    'notAfter': 'Dec 31 23:59:59 2030 GMT'}
                with patch.object(maintenance.ssl, 'create_default_context', return_value=context), \
                        patch.object(maintenance.socket, 'create_connection') as connect:
                    self.assertGreater(maintenance.certificate_expiration('miniapp.example.invalid', host), 0)
                connect.assert_called_once_with((host, 443), timeout=4)
                self.assertEqual(context.wrap_socket.call_args.kwargs['server_hostname'], 'miniapp.example.invalid')

    def test_tls_verification_failure_is_not_ignored(self):
        context = MagicMock()
        context.wrap_socket.side_effect = maintenance.ssl.SSLCertVerificationError('invalid certificate')
        with patch.object(maintenance.ssl, 'create_default_context', return_value=context), \
                patch.object(maintenance.socket, 'create_connection'), \
                self.assertRaises(maintenance.ssl.SSLCertVerificationError):
            maintenance.certificate_expiration('miniapp.example.invalid', '192.0.2.10')

    def test_rejections_are_not_hidden_by_zero_5xx(self):
        previous = {'boot': 1, 'requests': 10, 'errors': 0, 'rejected': 1}
        current = {'boot': 1, 'requests': 10, 'errors': 0, 'rejected': 4}
        self.assertIn('Перегрузка очереди', maintenance.http_issues(previous, current)[0])
        self.assertEqual(maintenance.http_issues(previous, {**current, 'boot': 2}), [])
        self.assertEqual(maintenance.http_issues({'boot': 1, 'requests': 10, 'errors': 0}, current), [])

    def test_three_failures_and_one_recovery(self):
        state = {}
        self.assertIsNone(maintenance.alert_decision(state, ['down'], 10000))
        self.assertIsNone(maintenance.alert_decision(state, ['down'], 10060))
        self.assertEqual(maintenance.alert_decision(state, ['down'], 10120), 'problem')
        state.update(last_alert=10120, alert_open=True)
        self.assertIsNone(maintenance.alert_decision(state, ['down'], 10180))
        self.assertEqual(maintenance.alert_decision(state, [], 10240), 'recovery')
        state['alert_open'] = False
        self.assertIsNone(maintenance.alert_decision(state, [], 10300))

    def test_short_vpn_failure_does_not_alert(self):
        state = {}
        maintenance.alert_decision(state, ['down'], 10000)
        maintenance.alert_decision(state, ['down'], 10060)
        self.assertIsNone(maintenance.alert_decision(state, [], 10120))
        self.assertEqual(state['consecutive_failures'], 0)

    def test_private_state_permissions_and_public_status(self):
        with tempfile.TemporaryDirectory() as root:
            private = Path(root) / 'private.json'
            public = Path(root) / 'public/status.json'
            maintenance.save_json(private, {'last_alert': 42})
            maintenance.save_json(public, {'issues': []}, 0o644)
            self.assertEqual(private.stat().st_mode & 0o777, 0o600)
            self.assertEqual(public.stat().st_mode & 0o777, 0o644)
            self.assertEqual(maintenance.read_json(private)['last_alert'], 42)

    def test_subprocess_errors_do_not_expose_credentials(self):
        with self.assertRaises(maintenance.Failure) as caught:
            maintenance.command(['sh', '-c', 'echo secret-token >&2; exit 1'], 'Безопасное сообщение')
        self.assertEqual(str(caught.exception), 'Безопасное сообщение')


if __name__ == '__main__':
    unittest.main()
