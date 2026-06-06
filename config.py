
import os
API_TOKEN=os.environ['NETZERO_API_TOKEN']
SITE_ID=os.environ['NETZERO_SITE_ID']
SENDGRID_API_KEY=os.environ['SENDGRID_API_KEY']
EMAIL_TO=os.environ['EMAIL_TO']
EMAIL_FROM=os.environ['EMAIL_FROM']
IMPORT_RATE=float(os.getenv('IMPORT_RATE','0.35'))
EXPORT_RATE=float(os.getenv('EXPORT_RATE','0.08'))
