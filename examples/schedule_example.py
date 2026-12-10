"""Read schedules; use --apply to add the Monday example with its collection ETag."""
import argparse
import json
import os
try:
    from .api_client import RelayApi, ApiError
except ImportError:  # Direct execution: python examples/schedule_example.py
    from api_client import RelayApi, ApiError


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', default='http://mpuw1801.local/api/v1')
    parser.add_argument('--apply', action='store_true', help='Add a Monday 03:15 cycle with a 10-second delay')
    args = parser.parse_args()
    key = os.environ.get('MPUW1801_API_KEY') or os.environ.get('ESP_RELAY_API_KEY')
    if not key:
        parser.error('Set MPUW1801_API_KEY to a generated key')
    api = RelayApi(args.base, key)
    schedules, headers = api.request('GET', '/schedules')
    if args.apply:
        try:
            schedules, headers = api.request('POST', '/schedules',
                {'hour': 3, 'minute': 15, 'delaySeconds': 10, 'days': [1]}, etag=headers['ETag'])
        except ApiError as error:
            if error.status == 412:
                parser.exit(1, 'Schedules changed. Read again and reconcile; no automatic retry was performed.\n')
            raise
    print(json.dumps(schedules, indent=2))


if __name__ == '__main__':
    main()
