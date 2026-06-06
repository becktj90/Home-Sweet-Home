
from datetime import date
from netzero_client import get_status
from storage import append_record
from report import build
from emailer import send_report
from charts import generate

data = get_status()

print(data)

live = data.get('live_status', {})

record={
'date':str(date.today()),
'solar':live.get('solar_power',0)/1000,
'home':live.get('load_power',0)/1000,
'grid_import':max(live.get('grid_power',0),0)/1000,
'grid_export':abs(min(live.get('grid_power',0),0))/1000
}

append_record(record)
generate()

report=build(record)
send_report(report)
print(report)
