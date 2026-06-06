
from pathlib import Path
import pandas as pd

CSV=Path('history.csv')

def append_record(record):
    df=pd.DataFrame([record])
    if CSV.exists():
        old=pd.read_csv(CSV)
        df=pd.concat([old,df]).drop_duplicates(subset=['date'],keep='last')
    df.to_csv(CSV,index=False)
