"""Uses the .NET SDK in the user's folder (~/.dotnet), where it installs without
administrator rights, when there is one, and keeps Avalonia's build from sending
statistics to its makers. Imported for that alone."""
import os

os.environ['AVALONIA_TELEMETRY_OPTOUT'] = '1'
_own = os.path.join(os.path.expanduser('~'), '.dotnet')
if os.path.isdir(os.path.join(_own, 'sdk')):
    os.environ['DOTNET_ROOT'] = _own
    os.environ['PATH'] = _own + os.pathsep + os.environ['PATH']
