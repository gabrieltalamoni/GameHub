"""Controle manual do letreiro via API do Pi, inclusive quando o PC não tem BLE."""
from PySide6.QtCore import QUrl
from PySide6.QtGui import QDesktopServices
from PySide6.QtWidgets import (QComboBox, QFormLayout, QGroupBox, QHBoxLayout,
                               QLineEdit, QMessageBox, QPushButton, QSpinBox)


def controls(window):
    group=QGroupBox("GameHub Pixel Display")
    form=QFormLayout(group)
    message=QLineEdit("GameHub")
    message.setMaxLength(80)
    form.addRow("Mensagem",message)
    gif=QComboBox()
    gif.addItems(["casa","jogar","trofeu","energia","alerta","cinema","noite"])
    form.addRow("Animação",gif)
    color=QComboBox()
    for label,value in [("Verde","#80dfad"),("Azul","#609aff"),("Âmbar","#ffc05c"),("Violeta","#bc80ff"),("Branco","#ffffff")]:
        color.addItem(label,value)
    form.addRow("Cor",color)
    brightness=QSpinBox()
    brightness.setRange(1,100)
    brightness.setValue(32)
    form.addRow("Brilho (%)",brightness)
    row=QHBoxLayout()
    def send(action,**values):
        payload={"action":action,**values}
        window.run(lambda:window.api.post("/api/pixel-display",payload),refresh=False)
    def manual():
        if message.text().strip():
            send("manual",content={"message":message.text(),"gif":gif.currentText(),
                                   "color":color.currentData(),"brightness":brightness.value()})
    for label,fn in [("Ligar",lambda:send("power",on=True)),("Desligar",lambda:send("power",on=False)),
                     ("Exibir",manual),("Automático",lambda:send("auto"))]:
        button=QPushButton(label)
        button.clicked.connect(fn)
        row.addWidget(button)
    form.addRow(row)
    def open_rules():
        if window.api.host:QDesktopServices.openUrl(QUrl(window.api.base+"/pixel-display"))
        else:QMessageBox.information(window,"Pixel Display","Aguarde a conexão com o Pi.")
    rules=QPushButton("Configurar automações")
    rules.clicked.connect(open_rules)
    form.addRow(rules)
    return group
