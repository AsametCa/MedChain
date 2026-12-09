// transport.h – README bolum 9: disariya veri arayuzu
// Paket yapilari Node 3 ile ORTAK espnow_protocol.h'tadir.
//   ESPNOW_ENABLED 1 -> espnow_tx.cpp (gercek ESP-NOW, Node 3'e)
//   ESPNOW_ENABLED 0 -> transport_stub.cpp (weak): her paket seri porta ozet
#pragma once
#include <stdint.h>
#include "espnow_protocol.h"

void transportBegin();     // radyo + ESP-NOW baslatma (stub'ta bos)
void transportService();   // ana dongunun her turunda, EN BASTA (PONG, tekrarlar)
// Paketi gonderim icin teslim eder. Olaylar kuyruga alinir (tekrar/bekletme
// espnow_tx'te). false -> paket kabul edilmedi.
bool transport_send(const uint8_t* data, uint8_t len);
// Node 3'un kanali bulundu mu (kanal taramasi bitti mi). Tarama sirasinda
// telemetri kurulmaz ve seq ilerlemez: Node 3 bu boslugu kayip saymasin.
bool transportLinked();
// Node 3 beacon'indaki run bayragi: true -> sistem calisiyor (dashboard
// "Baslat"). Acilista ve Node 3 kaybolunca false. Stub'ta hep true.
bool transportSystemRun();
