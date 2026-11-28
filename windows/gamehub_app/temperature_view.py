"""Gráfico e tabela de temperaturas da casa para o aplicativo Windows."""
from PySide6.QtCore import Qt,QPointF,QRectF
from PySide6.QtGui import QColor,QPainter,QPen
from PySide6.QtWidgets import QWidget,QComboBox,QLabel,QGridLayout,QTableWidget,QTableWidgetItem,QHeaderView

class TemperatureChart(QWidget):
    def __init__(self,days):
        super().__init__()
        self.days=days
        self.setMinimumHeight(260)
        self.setMaximumHeight(300)
    def paintEvent(self,event):
        painter=QPainter(self);painter.setRenderHint(QPainter.Antialiasing)
        present=[d for d in self.days if d["has_data"]]
        low=min((d["min"] for d in present),default=10)-1
        high=max((d["max"] for d in present),default=40)+1
        width=self.width()-80;height=self.height()-65
        x=lambda i:55+i*width/14
        y=lambda value:20+height-(value-low)/(high-low)*height
        for i in range(5):
            value=low+(high-low)*i/4
            painter.setPen(QPen(QColor("#30394d"),1))
            painter.drawLine(QPointF(55,y(value)),QPointF(55+width,y(value)))
            painter.setPen(QColor("#aab6cb"))
            painter.drawText(QRectF(0,y(value)-10,48,22),Qt.AlignRight,f"{value:.1f}°")
        for key,color in (("min","#68baff"),("max","#ff8b72")):
            previous=None;painter.setPen(QPen(QColor(color),2.5));painter.setBrush(QColor(color))
            for i,day in enumerate(self.days):
                if not day["has_data"]:
                    previous=None;continue
                point=QPointF(x(i),y(day[key]))
                if previous is not None:painter.drawLine(previous,point)
                painter.drawEllipse(point,3.5,3.5);previous=point
        painter.setPen(QColor("#aab6cb"))
        for i,day in enumerate(self.days):
            date=day["date"][8:]+"/"+day["date"][5:7]
            painter.drawText(QRectF(x(i)-28,self.height()-31,56,25),Qt.AlignCenter,date)
        painter.end()

def populate_history(layout,data,selected,on_select):
    sensors=data.get("sensors",[])
    if not sensors:
        layout.addWidget(QLabel("Aguardando os registros dos sensores da casa."));return ""
    selected=selected if any(s["id"]==selected for s in sensors) else sensors[0]["id"]
    selector=QComboBox()
    selector.setStyleSheet('QComboBox { background:#1b2238; padding:10px; border:1px solid #30394d; border-radius:8px; } QComboBox QAbstractItemView { background:#151b2c; selection-background-color:#245bb5; }')
    for sensor in sensors:selector.addItem(sensor["name"],sensor["id"])
    selector.setCurrentIndex(next(i for i,s in enumerate(sensors) if s["id"]==selected))
    selector.currentIndexChanged.connect(lambda i:on_select(selector.itemData(i)))
    layout.addWidget(selector)
    layout.addWidget(QLabel("Últimos 15 dias · Horários de São Paulo · Somente sensores da casa"))
    sensor=next(s for s in sensors if s["id"]==selected)
    present=[d for d in sensor["days"] if d["has_data"]]
    if present:
        cold=min(present,key=lambda d:d["min"]);hot=max(present,key=lambda d:d["max"])
        stats=QGridLayout()
        for i,(title,day,key,color) in enumerate([("Menor registrada",cold,"min","#68baff"),("Maior registrada",hot,"max","#ff8b72")]):
            label=QLabel(f'{title}: {day[key]:g} °C · {day["date"][8:]}/{day["date"][5:7]} às {day[key+"_time"]}')
            label.setStyleSheet("color:"+color+";font-size:13pt;padding:12px;")
            stats.addWidget(label,0,i)
        layout.addLayout(stats)
    layout.addWidget(QLabel("Azul: mínima registrada   ·   Coral: máxima registrada"))
    layout.addWidget(TemperatureChart(sensor["days"]))
    table=QTableWidget(15,3)
    table.setStyleSheet('QTableWidget { background:#151b2c; alternate-background-color:#1b2238; gridline-color:#30394d; border:1px solid #30394d; } QHeaderView::section { background:#222a40; color:#eceff4; padding:8px; border:0; }')
    table.setAlternatingRowColors(True)
    table.setHorizontalHeaderLabels(["Dia","Mínima","Máxima"])
    table.verticalHeader().setVisible(False)
    table.setEditTriggers(QTableWidget.NoEditTriggers)
    table.horizontalHeader().setSectionResizeMode(QHeaderView.Stretch)
    table.setMinimumHeight(15*46+34);table.setMaximumHeight(15*46+34)
    for i,day in enumerate(reversed(sensor["days"])):
        table.setRowHeight(i,46)
        date=day["date"][8:]+"/"+day["date"][5:7]
        if day["date"]==data["today"]:date="Hoje · "+date
        table.setItem(i,0,QTableWidgetItem(date))
        for j,key in enumerate(["min","max"],1):
            text=f'{day[key]:g} °C · {day[key+"_time"]}' if day["has_data"] else "Sem registro"
            table.setItem(i,j,QTableWidgetItem(text))
    layout.addWidget(table)
    note=QLabel(data.get("message",""));note.setWordWrap(True);layout.addWidget(note)
    return selected
