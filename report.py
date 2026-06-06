
from datetime import date
from config import IMPORT_RATE,EXPORT_RATE

def build(record):
    savings=(record['grid_export']*EXPORT_RATE)-(record['grid_import']*IMPORT_RATE)
    return f'''
Daily Energy Report

Date: {date.today()}

Solar: {record["solar"]:.1f} kWh
Home Usage: {record["home"]:.1f} kWh
Grid Import: {record["grid_import"]:.1f} kWh
Grid Export: {record["grid_export"]:.1f} kWh

Estimated Savings: ${savings:.2f}
'''
