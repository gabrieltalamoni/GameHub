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

    def test_cenas_cobrem_as_do_pi(self):
        self.assertEqual(set(pl.SCENES), {"jogar", "filme", "noite", "acesas", "apagar"})

    def test_cena_apagar_desliga(self):
        self.assertFalse(pl.SCENES["apagar"]["on"])

    def test_cenas_ligadas_tem_padrao_valido(self):
        for nome, cena in pl.SCENES.items():
            if not cena["on"]:
                continue
            self.assertIn(cena["pattern"], pl.PATTERN_BY_NAME, nome)
            self.assertEqual(len(cena["rgb"]), 3, nome)
            self.assertTrue(0 <= cena["bri"] <= 100, nome)

    def test_cena_desconhecida_e_recusada(self):
        luz = pl.Partylight()
        with self.assertRaises(pl.PartylightError):
            import asyncio
            asyncio.run(luz.apply_scene("inexistente"))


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

    def test_cena_apagar_so_desliga(self):
        import asyncio
        luz = pl.Partylight()
        luz._client = _ClienteFalso()
        r = asyncio.run(luz.apply_scene("apagar"))
        self.assertEqual(r, {"scene": "apagar", "on": False})
        self.assertEqual(len(luz._client.escritas), 1)
        self.assertEqual(luz._client.escritas[0][1][-1], 0x00)

    def test_cena_ligada_envia_ligar_padrao_e_cor(self):
        import asyncio
        luz = pl.Partylight()
        luz._client = _ClienteFalso()
        r = asyncio.run(luz.apply_scene("noite"))
        self.assertTrue(r["on"])
        self.assertEqual(r["pattern"], "freeze")
        self.assertEqual(len(luz._client.escritas), 3)
        self.assertEqual(luz._client.escritas[2][1][-3:], bytes(pl.scale((255, 140, 40), 8)))


if __name__ == "__main__":
    unittest.main()
