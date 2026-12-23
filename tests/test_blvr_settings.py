"""Saved launch preferences and runtime validation failure/recovery."""
import importlib.util
from contextlib import nullcontext
import json
from pathlib import Path
import struct
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

SPEC = importlib.util.spec_from_file_location('blvr_settings', Path(__file__).resolve().parents[1] / 'scripts/blvr_settings.py')
settings = importlib.util.module_from_spec(SPEC); SPEC.loader.exec_module(settings)

class SettingsTest(unittest.TestCase):
    def test_registered_runtime_precedes_meta_and_vdxr_is_discovered(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            meta=root/'Oculus/Support/oculus-runtime/oculus_openxr_64.json'
            meta.parent.mkdir(parents=True);meta.write_text('{}')
            steam=root/'steamxr_win64.json';steam.write_text('{}')
            vdxr=root/'Virtual Desktop Streamer/OpenXR/virtualdesktop-openxr.json'
            vdxr.parent.mkdir(parents=True);vdxr.write_text('{}')
            registered=str(steam)
            registry=SimpleNamespace(HKEY_LOCAL_MACHINE=0,KEY_READ=1,KEY_WOW64_64KEY=2,
                OpenKey=lambda *args: nullcontext(object()),
                QueryValueEx=lambda *args: (registered,1),
                EnumValue=lambda *args: (_ for _ in ()).throw(OSError()))
            with patch.dict('sys.modules',{'winreg':registry}), patch.dict(settings.os.environ,{'ProgramFiles':str(root),'ProgramW6432':str(root),'ProgramFiles(x86)':str(root),'XR_RUNTIME_JSON':''}):
                self.assertEqual(settings.runtimes(),[str(steam),str(vdxr),str(meta)])
                registered=str(meta)
                self.assertEqual(settings.runtimes(),[str(meta),str(vdxr)])
                registered=str(steam);meta.unlink()
                self.assertEqual(settings.runtimes(),[str(steam),str(vdxr)])
                with patch.dict(settings.os.environ,{'XR_RUNTIME_JSON':str(vdxr)}):
                    self.assertEqual(settings.runtimes(),[str(vdxr),str(steam)])

    def test_repair_stale_settings_and_preserve_game_and_unknown_preferences(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            for text in ('null','[]','bad json'):
                (root/'settings.json').write_text(text)
                self.assertEqual(settings.load(root),settings.DEFAULTS)
            (root/'settings.json').write_text(json.dumps({'game_dir':'owned game','custom':'preserved','render_resolution':999999,'edge_aa':'false','guitar_volume':100}))
            loaded=settings.load(root)
            self.assertNotIn('guitar_volume',loaded)
            self.assertEqual(loaded['render_resolution'],1536)
            saved=settings.save(root,{**loaded,'guitar_height_cm':60,'frame_limit_fps':120})
            self.assertEqual(saved['game_dir'],'owned game');self.assertEqual(saved['custom'],'preserved')
            self.assertEqual(settings.load(root)['guitar_height_cm'],60)

    def test_combat_feel_preferences_save_and_repair(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            (root/'settings.json').write_text(json.dumps({'axe_weight_percent':101,'blade_trails':0,'button_attack_animation':'yes'}))
            loaded=settings.load(root)
            self.assertEqual((loaded['axe_weight_percent'],loaded['blade_trails'],loaded['button_attack_animation']),(60,True,False))
            settings.save(root,{**loaded,'axe_weight_percent':'0','blade_trails':False,'button_attack_animation':True})
            loaded=settings.load(root)
            self.assertEqual((loaded['axe_weight_percent'],loaded['blade_trails'],loaded['button_attack_animation']),(0,False,True))
            for key,value in [('axe_weight_percent',101),('blade_trails','false'),('button_attack_animation',1)]:
                with self.subTest(key=key),self.assertRaises(ValueError):
                    settings.save(root,{key:value})

    def test_invalid_preferences_or_failed_write_preserve_last_working_settings(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);settings.save(root,settings.DEFAULTS)
            before=(root/'settings.json').read_bytes()
            for key,value in [('frame_limit_fps',0),('guitar_distance_cm',101),('render_resolution','1536.0'),('edge_aa','false')]:
                with self.subTest(key=key),self.assertRaises(ValueError):
                    settings.save(root,{key:value})
                self.assertEqual((root/'settings.json').read_bytes(),before)
            with patch.object(settings.os,'replace',side_effect=PermissionError('File is locked')):
                with self.assertRaises(PermissionError):settings.save(root,{'guitar_distance_cm':40})
            self.assertEqual((root/'settings.json').read_bytes(),before)
            self.assertEqual(list(root.glob('settings.*.tmp')),[])

    def test_runtime_relative_library_and_architecture(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);runtime=root/'runtime.json';library=root/'runtime.dll'
            data=bytearray(134);data[:2]=b'MZ';struct.pack_into('<I',data,60,128);data[128:132]=b'PE\0\0'
            struct.pack_into('<H',data,132,0x8664);library.write_bytes(data)
            runtime.write_text(json.dumps({'runtime':{'library_path':'runtime.dll'}}))
            self.assertEqual(settings.validate_runtime(runtime),str(runtime.resolve()))
            struct.pack_into('<H',data,132,0x14c);library.write_bytes(data)
            with self.assertRaisesRegex(ValueError,'64-bit'):settings.validate_runtime(runtime)
            library.unlink()
            with self.assertRaises(ValueError):settings.validate_runtime(runtime)

if __name__=='__main__':unittest.main()
