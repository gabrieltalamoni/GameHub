import ast
import copy
import io
from pathlib import Path
import sys
import unittest
from unittest.mock import Mock,patch
from PIL import Image

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'gamehub'))
import camera
import store


class CameraTests(unittest.TestCase):
    def setUp(self):
        self.cfg={'camera_host':'192.168.3.25','camera_port':80,'camera_username':'admin',
                  'camera_password':'senha de teste','camera_channels':[1,2]}
        self.cache=copy.deepcopy(camera._cache)
        self.generation=camera._generation
        camera._cache.clear()
        self.save=patch.object(store,'save_config').start()
    def tearDown(self):
        patch.stopall()
        camera._cache.clear();camera._cache.update(self.cache)
        camera._generation=self.generation
    def test_cache_e_sem_consulta_antes_configurar(self):
        fetch=Mock(return_value=b'jpeg de teste')
        with self.assertRaises(camera.CameraError):camera.snapshot(1,{},fetch)
        fetch.assert_not_called()
        with patch.object(camera.time,'time',return_value=100):first=camera.snapshot(1,self.cfg,fetch)
        with patch.object(camera.time,'time',return_value=102):second=camera.snapshot(1,self.cfg,fetch)
        self.assertEqual(first,second);self.assertEqual(fetch.call_count,1)
        with patch.object(camera.time,'time',return_value=106):camera.snapshot(1,self.cfg,fetch)
        self.assertEqual(fetch.call_count,2)
    def test_canal_nao_selecionado_nao_consulta(self):
        fetch=Mock()
        with self.assertRaises(camera.CameraError):camera.snapshot(3,self.cfg,fetch)
        fetch.assert_not_called()
    def test_falha_de_autenticacao_pausa_e_nao_repete(self):
        fetch=Mock(side_effect=PermissionError('segredo'))
        for _ in range(2):
            with self.assertRaises(camera.CameraError) as error:camera.snapshot(1,self.cfg,fetch)
            self.assertNotIn('segredo',str(error.exception))
        self.assertTrue(self.cfg['camera_paused']);self.assertEqual(fetch.call_count,1)
        self.save.assert_called_once()
    def test_erro_de_rede_nao_vaza_excecao(self):
        with self.assertRaises(camera.CameraError) as error:
            camera.snapshot(1,self.cfg,Mock(side_effect=RuntimeError('TOKEN senha de teste')))
        self.assertNotIn('TOKEN',str(error.exception))
        self.assertNotIn('senha de teste',str(error.exception))
    def test_configuracao_preserva_senha_e_limpa_cache(self):
        camera._cache[1]=(100,b'antiga')
        result=camera.configure(self.cfg,{'channels':'4, 2, 4','password':''})
        self.assertEqual(result['channels'],[2,4])
        self.assertEqual(self.cfg['camera_password'],'senha de teste')
        self.assertNotIn('password',result)
        self.assertEqual(camera._cache,{})
        self.assertIn('camera_password',store.SECRET_FIELDS)
        camera.configure(self.cfg,{'disconnect':True})
        self.assertFalse(camera.settings(self.cfg)['configured'])
    def test_rejeita_endereco_externo_e_canais_invalidos(self):
        for data in [{'host':'8.8.8.8'},{'host':'http://192.168.3.25/x'}, {'host':'127.0.0.1'},
                     {'port':0},{'channels':'0, 1'},{'channels':'33'},{'channels':[]},{'channels':'1.5'}]:
            with self.subTest(data=data),self.assertRaises(ValueError):camera.configure(self.cfg,data)
        self.save.assert_not_called()
    def test_troca_de_configuracao_descarta_imagem_antiga(self):
        def fetch(*args):
            camera.configure(self.cfg,{'host':'192.168.3.26'})
            return b'privado'
        with self.assertRaises(camera.CameraError):camera.snapshot(1,self.cfg,fetch)
        self.assertEqual(camera._cache,{})
    def response(self,body,status=200):
        response=Mock(status_code=status)
        response.__enter__=Mock(return_value=response)
        response.__exit__=Mock(return_value=False)
        response.iter_content.return_value=[body]
        return response
    def test_snapshot_digest_reduz_jpeg_e_nao_segue_redirect(self):
        raw=io.BytesIO();Image.new('RGB',(1600,900)).save(raw,format='JPEG')
        session=Mock();session.get.return_value=self.response(raw.getvalue())
        with patch.object(camera.requests,'Session',return_value=session):
            body=camera._download(camera.settings(self.cfg),self.cfg['camera_password'],1)
        with Image.open(io.BytesIO(body)) as image:self.assertEqual(image.size,(960,540))
        self.assertFalse(session.get.call_args.kwargs['allow_redirects'])
        self.assertFalse(session.trust_env)
        self.assertEqual(session.auth.__class__.__name__,'HTTPDigestAuth')
        session.close.assert_called_once()
    def test_respostas_grandes_redirect_e_nao_jpeg_sao_recusadas(self):
        raw=io.BytesIO();Image.new('RGB',(2,2)).save(raw,format='PNG')
        for response in [self.response(b'x'*(camera.MAX_BYTES+1)),self.response(b'',302),self.response(raw.getvalue())]:
            session=Mock();session.get.return_value=response
            with patch.object(camera.requests,'Session',return_value=session),self.assertRaises(camera.CameraError):
                camera._download(camera.settings(self.cfg),self.cfg['camera_password'],1)
            session.close.assert_called_once()
    def test_api_esconde_senha_e_entrega_apenas_jpeg(self):
        from flask import Flask,request,jsonify,send_file
        app=Flask('camera-test')
        namespace=dict(app=app,request=request,jsonify=jsonify,send_file=send_file,io=io,camera=camera,cfg=self.cfg,store=store)
        tree=ast.parse((Path(__file__).resolve().parents[1]/'gamehub/app.py').read_text(encoding='utf-8'))
        names={'api_camera_get','api_camera_config','api_camera_snapshot','api_config_get'}
        functions=[node for node in tree.body if isinstance(node,ast.FunctionDef) and node.name in names]
        exec(compile(ast.Module(body=functions,type_ignores=[]),'app.py','exec'),namespace)
        client=app.test_client()
        self.assertNotIn('senha de teste',client.get('/api/camera').text)
        self.assertIs(client.get('/api/config').json['camera_password'],True)
        self.assertEqual(client.post('/api/camera/config',json={'host':'8.8.8.8'}).status_code,400)
        with patch.object(camera,'snapshot',return_value=(100,b'jpeg de teste')):
            response=client.get('/api/camera/1.jpg')
        self.assertEqual(response.content_type,'image/jpeg')
        self.assertEqual(response.headers['Cache-Control'],'no-store')
        self.assertEqual(response.headers['X-Snapshot-At'],'100')


if __name__=='__main__':unittest.main()
