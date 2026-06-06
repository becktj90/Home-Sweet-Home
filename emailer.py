
from sendgrid import SendGridAPIClient
from sendgrid.helpers.mail import Mail
from config import SENDGRID_API_KEY,EMAIL_FROM,EMAIL_TO

def send_report(body):
    msg=Mail(
        from_email=EMAIL_FROM,
        to_emails=EMAIL_TO,
        subject='NetZero Daily Energy Report',
        plain_text_content=body
    )
    SendGridAPIClient(SENDGRID_API_KEY).send(msg)
