"""Create a self-contained offline proposal from the repo root."""
import base64
from pathlib import Path

page = Path('proposal.html').read_text()
for name in ['guitar', 'voice', 'wet']:
    audio = Path(f'demo/{name}.wav')
    uri = 'data:audio/wav;base64,' + base64.b64encode(audio.read_bytes()).decode()
    page = page.replace(audio.as_posix(), uri)
Path('vocoooder.html').write_text(page)
