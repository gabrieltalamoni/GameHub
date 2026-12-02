# Testes do canal BLE do JBL PartyLight Stick, com aparelho simulado.
# SPDX-License-Identifier: GPL-3.0-or-later

import unittest

from gamehub_app import partylight as pl


class ProtocoloTests(unittest.TestCase):
    def test_quadro_simples(self):
        self.assertEqual(pl.encode(0x11), bytes([0xAA, 0x11, 0x00]))

    def test_quadro_com_dados(self):
        self.assertEqual(pl.encode(0x33, b"\x01\x02"), bytes([0xAA, 0x33, 0x02, 0x01, 0x02]))

    def test_decode_separa_dois_quadros(self):
        buf = bytes([0xAA, 0x12, 0x01, 0x31, 0xAA, 0x32, 0x01, 0x0D])
        self.assertEqual(pl.decode(buf), [(0x12, b"\x31"), (0x32, b"\x0D")])

    def test_decode_ignora_lixo_no_inicio(self):
        self.assertEqual(pl.decode(b"\x00\x01\xAA\x12\x01\x31"), [])

    def test_tlv_pula_indice_do_dispositivo(self):
        data = bytes([0x00, 0x31, 0x02, 0x21, 0x09, 0x37, 0x01, 0xAA])
        self.assertEqual(pl.parse_tlv(data), {0x31: b"\x21\x09", 0x37: b"\xaa"})

    def test_tlv_para_no_truncado(self):
        data = bytes([0x00, 0x31, 0x05, 0x21])
        self.assertEqual(pl.parse_tlv(data), {})

    def test_brilho_escala_a_cor(self):
        self.assertEqual(pl.scale((200, 100, 50), 50), (100, 50, 25))
        self.assertEqual(pl.scale((200, 100, 50), 0), (0, 0, 0))
        self.assertEqual(pl.scale((200, 100, 50), 150), (200, 100, 50))

    def test_comando_de_cor_leva_rgb(self):
        frame = pl.set_light_color((198, 255, 0))
        self.assertEqual(frame, bytes([0xAA, 0x33, 0x09, 0x00, 0x36, 0x01, 0x01,
                                       0x32, 0x03, 198, 255, 0]))

    def test_comando_de_padrao(self):
        self.assertEqual(pl.set_light_mode(0x0D),
                         bytes([0xAA, 0x33, 0x04, 0x00, 0x31, 0x01, 0x0D]))

    def test_comando_de_ligar_e_desligar(self):
        self.assertEqual(pl.set_light_on(True),
                         bytes([0xAA, 0x33, 0x04, 0x00, 0x99, 0x01, 0x01]))
        self.assertEqual(pl.set_light_on(False),
                         bytes([0xAA, 0x33, 0x04, 0x00, 0x99, 0x01, 0x00]))

    def test_padrao_desconhecido_e_recusado(self):
        luz = pl.Partylight()
        with self.assertRaises(pl.PartylightError):
            import asyncio
            asyncio.run(luz.set_pattern("inexistente"))


class _ClienteFalso:
    def __init__(self):
        self.escritas = []
        self.is_connected = True

    async def write_gatt_char(self, uuid, frame, response=True):
        self.escritas.append((uuid, bytes(frame)))


class EnvioTests(unittest.TestCase):
    def test_sem_conexao_falha(self):
        luz = pl.Partylight()
        with self.assertRaises(pl.PartylightError):
            import asyncio
            asyncio.run(luz.set_on(True))

    def test_cor_usa_brilho(self):
        import asyncio
        luz = pl.Partylight()
        luz._client = _ClienteFalso()
        asyncio.run(luz.set_color((200, 100, 50), 50))
        uuid, frame = luz._client.escritas[0]
        self.assertEqual(uuid, pl.WRITE_UUID)
        self.assertEqual(frame[-3:], bytes([100, 50, 25]))


if __name__ == "__main__":
    unittest.main()
