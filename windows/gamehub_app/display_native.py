"""Consulta, validação e aplicação de monitores pela API CCD do Windows."""
import ctypes as C
import hashlib,json
U=C.c_uint32
I=C.c_int32
class LUID(C.Structure): _fields_=[('LowPart',U),('HighPart',I)]
class POINTL(C.Structure): _fields_=[('x',I),('y',I)]
class RECT(C.Structure): _fields_=[('left',I),('top',I),('right',I),('bottom',I)]
class RATIONAL(C.Structure): _fields_=[('Numerator',U),('Denominator',U)]
class REGION(C.Structure): _fields_=[('cx',U),('cy',U)]
class SIGNAL(C.Structure):
    _fields_=[('pixelRate',C.c_uint64),('hSyncFreq',RATIONAL),('vSyncFreq',RATIONAL),
              ('activeSize',REGION),('totalSize',REGION),('videoStandard',U),('scanLineOrdering',U)]
class TARGET_MODE(C.Structure): _fields_=[('signal',SIGNAL)]
class SOURCE_MODE(C.Structure): _fields_=[('width',U),('height',U),('pixelFormat',U),('position',POINTL)]
class DESKTOP_MODE(C.Structure): _fields_=[('PathSourceSize',POINTL),('DesktopImageRegion',RECT),('DesktopImageClip',RECT)]
class MODE_UNION(C.Union): _fields_=[('targetMode',TARGET_MODE),('sourceMode',SOURCE_MODE),('desktopMode',DESKTOP_MODE)]
class MODE(C.Structure):
    _anonymous_=('mode',)
    _fields_=[('infoType',U),('id',U),('adapterId',LUID),('mode',MODE_UNION)]
class SOURCE(C.Structure): _fields_=[('adapterId',LUID),('id',U),('modeInfoIdx',U),('statusFlags',U)]
class TARGET(C.Structure):
    _fields_=[('adapterId',LUID),('id',U),('modeInfoIdx',U),('outputTechnology',U),('rotation',U),
              ('scaling',U),('refreshRate',RATIONAL),('scanLineOrdering',U),('targetAvailable',I),('statusFlags',U)]
class PATH(C.Structure): _fields_=[('sourceInfo',SOURCE),('targetInfo',TARGET),('flags',U)]
class HEADER(C.Structure): _fields_=[('type',U),('size',U),('adapterId',LUID),('id',U)]
class SOURCE_NAME(C.Structure): _fields_=[('header',HEADER),('name',C.c_wchar*32)]
class TARGET_NAME(C.Structure):
    _fields_=[('header',HEADER),('flags',U),('outputTechnology',U),('edidManufactureId',C.c_uint16),
              ('edidProductCodeId',C.c_uint16),('connectorInstance',U),('name',C.c_wchar*64),('path',C.c_wchar*128)]

def api():
    user=C.WinDLL('user32',use_last_error=True)
    user.GetDisplayConfigBufferSizes.argtypes=[U,C.POINTER(U),C.POINTER(U)]
    user.GetDisplayConfigBufferSizes.restype=I
    user.QueryDisplayConfig.argtypes=[U,C.POINTER(U),C.POINTER(PATH),C.POINTER(U),C.POINTER(MODE),C.c_void_p]
    user.QueryDisplayConfig.restype=I
    user.DisplayConfigGetDeviceInfo.argtypes=[C.c_void_p]
    user.DisplayConfigGetDeviceInfo.restype=I
    return user

def query(flags=1):
    user=api()
    for _ in range(8):
        np,nm=U(),U()
        code=user.GetDisplayConfigBufferSizes(flags,C.byref(np),C.byref(nm))
        if code:raise OSError(code,'Não foi possível contar os monitores')
        paths=(PATH*np.value)();modes=(MODE*nm.value)()
        code=user.QueryDisplayConfig(flags,C.byref(np),paths,C.byref(nm),modes,None)
        if code==122:continue
        if code:raise OSError(code,'Não foi possível consultar os monitores')
        return list(paths[:np.value]),list(modes[:nm.value])
    raise OSError('A configuração de vídeo está mudando; tente novamente.')

def names(path):
    user=api()
    source=SOURCE_NAME();source.header=HEADER(1,C.sizeof(source),path.sourceInfo.adapterId,path.sourceInfo.id)
    target=TARGET_NAME();target.header=HEADER(2,C.sizeof(target),path.targetInfo.adapterId,path.targetInfo.id)
    user.DisplayConfigGetDeviceInfo(C.byref(source))
    user.DisplayConfigGetDeviceInfo(C.byref(target))
    identity=target.path or (str(path.targetInfo.adapterId.HighPart)+':'+str(path.targetInfo.adapterId.LowPart)+':'+str(path.targetInfo.id))
    return {'id':hashlib.sha256(identity.casefold().encode()).hexdigest()[:20],
            'name':target.name or source.name or 'Monitor','device':source.name,
            'active':bool(path.flags&1),'available':bool(path.targetInfo.targetAvailable),
            'virtual':'mtt' in identity.casefold() or 'vdd' in target.name.casefold(),
            'path':target.path}

def inventory():
    paths,modes=query()
    result={}
    for path in paths:
        item=names(path)
        if not item['available'] and not item['path']:continue
        index=path.sourceInfo.modeInfoIdx
        if item['active'] and index<len(modes) and modes[index].infoType==1:
            mode=modes[index].sourceMode
            item.update(width=mode.width,height=mode.height,x=mode.position.x,y=mode.position.y)
        previous=result.get(item['id'])
        if previous is None or item['active']:
            result[item['id']]=item
    return sorted(result.values(),key=lambda i:(not i['active'],i['device']))

if __name__=='__main__':
    print(json.dumps({'sizes':[C.sizeof(PATH),C.sizeof(MODE),C.sizeof(TARGET_NAME)],'monitors':inventory()},ensure_ascii=False,indent=2))

# Alterações são feitas somente pelos métodos validate/apply/restore.
import base64

class PREFERRED(C.Structure):
    _fields_=[('header',HEADER),('width',U),('height',U),('targetMode',TARGET_MODE)]

def clone(value):
    return type(value).from_buffer_copy(bytes(value))

def unpack(data,kind):
    raw=base64.b64decode(data,validate=True)
    if len(raw)%C.sizeof(kind):raise ValueError("Configuração de vídeo inválida.")
    return [kind.from_buffer_copy(raw[i:i+C.sizeof(kind)]) for i in range(0,len(raw),C.sizeof(kind))]

def pack(values):
    return base64.b64encode(b''.join(bytes(v) for v in values)).decode()

def source_key(path):
    return path.sourceInfo.adapterId.HighPart,path.sourceInfo.adapterId.LowPart,path.sourceInfo.id

class NativeDisplays:
    def inventory(self):
        return inventory()

    def capture(self):
        paths,modes=query(2)
        return {'paths':pack(paths),'modes':pack(modes),'ids':[names(p)['id'] for p in paths]}

    def _set(self,paths,modes,flags):
        user=api()
        user.SetDisplayConfig.argtypes=[U,C.POINTER(PATH),U,C.POINTER(MODE),U]
        user.SetDisplayConfig.restype=I
        code=user.SetDisplayConfig(len(paths),(PATH*len(paths))(*paths),len(modes),(MODE*len(modes))(*modes),flags)
        if code:raise OSError(code,"O Windows não aceitou esta combinação de telas.")

    def restore(self,snapshot):
        self._set(unpack(snapshot['paths'],PATH),unpack(snapshot['modes'],MODE),0x80|0x20|0x400)

    def save(self):
        paths,modes=query(2)
        self._set(paths,modes,0x80|0x20|0x200)

    def plan(self,selected,layout):
        all_paths,_=query(1)
        current_paths,current_modes=query(2)
        available={}
        for path in all_paths:
            item=names(path)
            if item['available']:available.setdefault(item['id'],[]).append(path)
        current={names(p)['id']:p for p in current_paths}
        info={i['id']:i for i in self.inventory()}
        if not selected or any(i not in info or info[i]['virtual'] or not info[i]['available'] for i in selected):
            raise ValueError("Escolha pelo menos uma tela física conectada.")
        virtual=[i for i in current if info.get(i,{}).get('virtual')]
        wanted=list(dict.fromkeys(selected+virtual))
        saved_paths=unpack(layout['paths'],PATH)
        saved_modes=unpack(layout['modes'],MODE)
        saved=dict(zip(layout['ids'],saved_paths))
        options={}
        for identity in wanted:
            previous=current.get(identity,saved.get(identity))
            options[identity]=sorted(available.get(identity,[]),key=lambda p:(
                not bool(p.flags&1),source_key(p)!=source_key(previous) if previous is not None else True))
        assignment={}
        def choose(index,used):
            if index==len(wanted):return True
            identity=wanted[index]
            for candidate in options[identity]:
                key=source_key(candidate)
                if key in used:continue
                assignment[identity]=candidate
                if choose(index+1,used|{key}):return True
            assignment.pop(identity,None)
            return False
        if not choose(0,set()):raise ValueError("Não há saídas independentes suficientes para esta combinação.")
        paths=[];modes=[];positions=[]
        for identity in wanted:
            path=clone(assignment[identity])
            old=current.get(identity) if identity in virtual else saved.get(identity,current.get(identity))
            old_modes=current_modes if identity in virtual or identity not in saved else saved_modes
            source=None;target=None
            if old is not None:
                si,ti=old.sourceInfo.modeInfoIdx,old.targetInfo.modeInfoIdx
                if si<len(old_modes) and old_modes[si].infoType==1:source=clone(old_modes[si])
                if ti<len(old_modes) and old_modes[ti].infoType==2:target=clone(old_modes[ti])
                path.targetInfo.rotation=old.targetInfo.rotation
                path.targetInfo.scaling=old.targetInfo.scaling
                path.targetInfo.refreshRate=old.targetInfo.refreshRate
                path.targetInfo.scanLineOrdering=old.targetInfo.scanLineOrdering
            if source is None:
                preferred=PREFERRED()
                preferred.header=HEADER(3,C.sizeof(preferred),path.targetInfo.adapterId,path.targetInfo.id)
                result=api().DisplayConfigGetDeviceInfo(C.byref(preferred))
                if result:raise OSError(result,"Não foi possível ler a resolução desta tela.")
                source=MODE();source.infoType=1
                source.sourceMode=SOURCE_MODE(preferred.width,preferred.height,4,POINTL(100000+len(paths),0))
                target=MODE();target.infoType=2;target.targetMode=preferred.targetMode
            source.adapterId=path.sourceInfo.adapterId;source.id=path.sourceInfo.id
            positions.append((identity,source.sourceMode.position.x,source.sourceMode.position.y,source.sourceMode.width))
            path.sourceInfo.modeInfoIdx=len(modes);modes.append(source)
            if target is not None:
                target.adapterId=path.targetInfo.adapterId;target.id=path.targetInfo.id
                path.targetInfo.modeInfoIdx=len(modes);modes.append(target)
            else:path.targetInfo.modeInfoIdx=0xffffffff
            path.flags=1
            paths.append(path)
        # Mantém ordem e alinhamento vertical, fechando os espaços das telas retiradas.
        ordered=sorted(positions,key=lambda x:x[1])
        primary=next((x[0] for x in positions if x[1]==0 and x[2]==0),ordered[0][0])
        offsets={};left=0
        for identity,x,y,width in ordered:offsets[identity]=left;left+=width
        py=next(x[2] for x in positions if x[0]==primary)
        for path,position in zip(paths,positions):
            modes[path.sourceInfo.modeInfoIdx].sourceMode.position=POINTL(offsets[position[0]]-offsets[primary],position[2]-py)
        paths.sort(key=lambda p:modes[p.sourceInfo.modeInfoIdx].sourceMode.position.x!=0)
        return paths,modes

    def validate(self,selected,layout):
        paths,modes=self.plan(selected,layout)
        self._set(paths,modes,0x40|0x20|0x400)

    def apply(self,selected,layout):
        paths,modes=self.plan(selected,layout)
        self._set(paths,modes,0x80|0x20|0x400)
