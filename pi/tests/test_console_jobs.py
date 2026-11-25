"""Operações assíncronas do painel, sem rede ou aparelhos reais."""
import ast
import asyncio
import copy
import sys
import time
import unittest
from pathlib import Path
from unittest.mock import AsyncMock, Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
import consoles


class ConsoleJobsTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.old_loop = consoles._loop
        self.old_state = copy.deepcopy(consoles.state)
        self.old_jobs = dict(consoles._jobs)
        consoles._loop = asyncio.get_running_loop()
        consoles._jobs.clear()
        for item in consoles.state.values():
            item["busy"] = False

    async def asyncTearDown(self):
        consoles._loop = self.old_loop
        consoles.state.clear()
        consoles.state.update(self.old_state)
        consoles._jobs.clear()
        consoles._jobs.update(self.old_jobs)

    async def completed(self, job_id):
        async def poll():
            while not consoles.job_status(job_id)["done"]:
                await asyncio.sleep(.001)
            return consoles.job_status(job_id)
        return await asyncio.wait_for(poll(), 1)

    async def test_aceita_imediatamente_e_entrega_resultado(self):
        entered, release = asyncio.Event(), asyncio.Event()
        async def execute(*args):
            entered.set()
            await release.wait()
            return "PS5 em repouso."
        with patch.object(consoles, "_execute", side_effect=execute):
            accepted = consoles.start_job("ps5", "sleep")
            self.assertTrue(accepted["ok"])
            self.assertGreaterEqual(len(accepted["job_id"]), 32)
            self.assertEqual(consoles.job_status(accepted["job_id"]), {"done": False})
            await entered.wait()
            self.assertTrue(consoles.state["ps5"]["busy"])
            release.set()
            self.assertEqual(await self.completed(accepted["job_id"]),
                             {"done": True, "ok": True, "message": "PS5 em repouso."})
            self.assertFalse(consoles.state["ps5"]["busy"])

    async def test_job_bloqueia_comando_sincrono(self):
        release = asyncio.Event()
        with patch.object(consoles, "_execute", new=AsyncMock(side_effect=lambda *a: None)) as execute:
            async def hold(*args):
                await release.wait()
                return "feito"
            execute.side_effect = hold
            job = consoles.start_job("xbox", "wake")
            result = await asyncio.to_thread(consoles.command, "xbox", "sleep", {})
            self.assertFalse(result["ok"])
            self.assertIn("andamento", result["message"])
            release.set()
            await self.completed(job["job_id"])
            self.assertEqual(execute.await_count, 1)

    async def test_sincrono_bloqueia_job(self):
        entered, release = asyncio.Event(), asyncio.Event()
        async def execute(*args):
            entered.set()
            await release.wait()
            return "feito"
        with patch.object(consoles, "_execute", side_effect=execute) as execute:
            pending = asyncio.create_task(asyncio.to_thread(consoles.command, "ps5", "wake", {}))
            await entered.wait()
            self.assertFalse(consoles.start_job("ps5", "sleep")["ok"])
            release.set()
            self.assertTrue((await pending)["ok"])
            self.assertEqual(execute.await_count, 1)

    async def test_expiracao_e_limite_do_catalogo(self):
        for i in range(consoles.JOB_LIMIT):
            consoles._jobs[str(i)] = {"expires": time.monotonic() + 300, "result": {"ok": True, "message": "fim"}}
        with patch.object(consoles, "_execute", new=AsyncMock(return_value="fim")) as execute:
            self.assertFalse(consoles.start_job("ps5", "wake")["ok"])
            execute.assert_not_called()
            for job in consoles._jobs.values():
                job["expires"] = 0
            self.assertFalse(consoles.job_status("0")["ok"])
            accepted = consoles.start_job("ps5", "wake")
            self.assertTrue(accepted["ok"])
            await self.completed(accepted["job_id"])
            self.assertEqual(len(consoles._jobs), 1)

    async def test_nao_permite_pareamento_ou_autenticacao(self):
        with patch.object(consoles, "_execute", new=AsyncMock()) as execute:
            for console, action in (("ps5", "pair"), ("xbox", "auth_complete"), ("xbox", "select"),
                                    ("outro", "wake"), ({}, "wake"), ("ps5", ["wake"])):
                self.assertFalse(consoles.start_job(console, action)["ok"])
            execute.assert_not_called()
        self.assertEqual(consoles._jobs, {})

    async def test_timeout_cancela_e_libera_console(self):
        canceled = asyncio.Event()
        async def slow(*args):
            try:
                await asyncio.sleep(20)
            finally:
                canceled.set()
        # No Pi, 20 ms podiam vencer antes de a tarefa começar; isso exercitava
        # expiração na fila, já coberta separadamente, em vez de cancelamento.
        with patch.object(consoles, "OPERATION_TIMEOUT", .5), patch.object(consoles, "_execute", side_effect=slow):
            accepted = consoles.start_job("ps5", "sleep")
            result = await self.completed(accepted["job_id"])
        self.assertFalse(result["ok"])
        self.assertIn("não foi confirmado", result["message"])
        self.assertTrue(canceled.is_set())
        self.assertFalse(consoles.state["ps5"]["busy"])

    async def test_falha_sanitizada_e_sem_repeticao(self):
        with patch.object(consoles, "_execute", new=AsyncMock(side_effect=RuntimeError("token=SEGREDO"))) as execute:
            accepted = consoles.start_job("xbox", "wake")
            result = await self.completed(accepted["job_id"])
            self.assertFalse(result["ok"])
            self.assertNotIn("SEGREDO", str(result))
            self.assertEqual(execute.await_count, 1)

    async def test_operacao_que_ficou_velha_na_fila_nao_comeca(self):
        consoles.state["ps5"]["busy"] = True
        with patch.object(consoles, "_execute", new=AsyncMock()) as execute:
            result = await consoles._operation("ps5", "sleep", {}, time.monotonic() - 1)
        self.assertFalse(result["ok"])
        execute.assert_not_called()
        self.assertFalse(consoles.state["ps5"]["busy"])

    async def test_reserva_por_console_e_nao_global(self):
        release = asyncio.Event()
        async def execute(*args):
            await release.wait()
            return "feito"
        with patch.object(consoles, "_execute", side_effect=execute):
            first = consoles.start_job("ps5", "wake")
            second = consoles.start_job("xbox", "wake")
            self.assertTrue(first["ok"] and second["ok"])
            self.assertFalse(consoles.start_job("ps5", "sleep")["ok"])
            release.set()
            await self.completed(first["job_id"])
            await self.completed(second["job_id"])

    async def test_rota_rejeita_campos_secretos(self):
        source = Path(__file__).resolve().parents[1] / "gamehub" / "app.py"
        tree = ast.parse(source.read_text(encoding="utf-8"))
        fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "api_console_job_start")
        fn.decorator_list = []
        request = Mock()
        starter = Mock()
        namespace = {"request": request, "consoles": starter, "jsonify": lambda *a, **kw: a[0] if a else kw}
        exec(compile(ast.Module(body=[fn], type_ignores=[]), str(source), "exec"), namespace)
        for body in (None, [], {"console": "ps5", "action": "sleep", "pin": "12345678"}):
            request.get_json.return_value = body
            response, code = namespace["api_console_job_start"]()
            self.assertEqual(code, 400)
            self.assertFalse(response["ok"])
        starter.start_job.assert_not_called()


if __name__ == "__main__":
    unittest.main()
