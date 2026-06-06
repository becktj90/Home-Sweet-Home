
import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path

def generate():
    p=Path('history.csv')
    if not p.exists():
        return []
    df=pd.read_csv(p)
    if len(df)<2:
        return []
    charts=[]
    plt.figure()
    df['solar'].plot()
    plt.title('Solar Production')
    f='solar_trend.png'
    plt.savefig(f,bbox_inches='tight')
    charts.append(f)
    plt.close()
    return charts
