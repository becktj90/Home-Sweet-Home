
import requests
from config import API_TOKEN,SITE_ID

def get_status():
    r=requests.get(
        f'https://api.netzero.energy/api/v1/{SITE_ID}/config',
        headers={'Authorization':f'Bearer {API_TOKEN}'},
        timeout=30
    )
    r.raise_for_status()
    return r.json()
