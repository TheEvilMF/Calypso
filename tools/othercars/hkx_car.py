# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# Car collision files (Havok 2010.1.0-r1 packfile, PS3): read, dump, write back byte for byte, change, make new ones.   Notes: our notes
#
#   hkx_car.py dump <file.hkx> ... [-v]       what is in it (one line per body and shape; -v all points and planes)
#   hkx_car.py full <file.hkx>                every field of every object
#   hkx_car.py test <file.hkx> ...            read + write again, compare byte for byte
#   hkx_car.py regen <file.hkx> ...           make it again from only its points, planes and numbers, compare byte for byte (proof for "new")
#   hkx_car.py obj <file.hkx> <out.obj>       the shapes as a mesh (one object per hull), for Blender
#   hkx_car.py new <out.hkx> <spec.json>      make a file for a new car (see "spec" below)
#   hkx_car.py scale <in.hkx> <out.hkx> sx sy sz [dx dy dz]   all hulls scaled and moved (keeps everything else)
#   hkx_car.py link <in.hkx> <file.ngp> <out.hkx>   sets property 2 (place of the matching collision leaf in the .ngp); needed whenever the .ngp was built again
# As a module:  H=load(path); H.systems[i].bodies ...; save(H) -> bytes
#
# Layouts below come from the game's own reflection data (hkx_classes.py / hkx_layouts.py): (offset, name, type, subtype, class, array size, 1 = not serialized).
import struct,sys,math,json,os
LAYOUT={
'hkpPhysicsData':(0x18,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'worldCinfo','pointer','struct','hkpWorldCinfo',0,0),
  (0x00c,'systems','array','pointer','hkpPhysicsSystem',0,0),
]),
'hkpPhysicsSystem':(0x44,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'rigidBodies','array','pointer','hkpRigidBody',0,0),
  (0x014,'constraints','array','pointer','hkpConstraintInstance',0,0),
  (0x020,'actions','array','pointer','hkpAction',0,0),
  (0x02c,'phantoms','array','pointer','hkpPhantom',0,0),
  (0x038,'name','stringptr','void',None,0,0),
  (0x03c,'userData','ulong','void',None,0,0),
  (0x040,'active','bool','void',None,0,0),
]),
'hkpRigidBody':(0x220,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'world','pointer','void',None,0,1),
  (0x00c,'userData','ulong','void',None,0,0),
  (0x010,'collidable','struct','void','hkpLinkedCollidable',0,0),
  (0x06c,'multiThreadCheck','struct','void','hkMultiThreadCheck',0,0),
  (0x078,'name','stringptr','void',None,0,0),
  (0x07c,'properties','array','struct','hkpProperty',0,0),
  (0x088,'treeData','pointer','void',None,0,1),
  (0x08c,'material','struct','void','hkpMaterial',0,0),
  (0x098,'limitContactImpulseUtilAndFlag','pointer','void',None,0,1),
  (0x09c,'damageMultiplier','real','void',None,0,0),
  (0x0a0,'breakableBody','pointer','void',None,0,1),
  (0x0a4,'solverData','uint32','void',None,0,1),
  (0x0a8,'storageIndex','uint16','void',None,0,0),
  (0x0aa,'contactPointCallbackDelay','uint16','void',None,0,0),
  (0x0ac,'constraintsMaster','struct','void','hkpEntitySmallArraySerializeOverrideType',0,1),
  (0x0b4,'constraintsSlave','array','pointer','hkpConstraintInstance',0,1),
  (0x0c0,'constraintRuntime','array','uint8',None,0,1),
  (0x0cc,'simulationIsland','pointer','void',None,0,1),
  (0x0d0,'autoRemoveLevel','int8','void',None,0,0),
  (0x0d1,'numShapeKeysInContactPointProperties','uint8','void',None,0,0),
  (0x0d2,'responseModifierFlags','uint8','void',None,0,0),
  (0x0d4,'uid','uint32','void',None,0,0),
  (0x0d8,'spuCollisionCallback','struct','void','hkpEntitySpuCollisionCallback',0,0),
  (0x0e0,'motion','struct','void','hkpMaxSizeMotion',0,0),
  (0x200,'contactListeners','struct','void','hkpEntitySmallArraySerializeOverrideType',0,1),
  (0x208,'actions','struct','void','hkpEntitySmallArraySerializeOverrideType',0,1),
  (0x210,'localFrame','pointer','struct','hkLocalFrame',0,0),
  (0x214,'extendedListeners','pointer','struct','hkpEntityExtendedListeners',0,1),
  (0x218,'npData','uint32','void',None,0,0),
]),
'hkpLinkedCollidable':(0x5c,[
  (0x000,'shape','pointer','struct','hkpShape',0,0),
  (0x004,'shapeKey','uint32','void',None,0,0),
  (0x008,'motion','pointer','void',None,0,1),
  (0x00c,'parent','pointer','struct','hkpCdBody',0,1),
  (0x010,'ownerOffset','int8','void',None,0,1),
  (0x011,'forceCollideOntoPpu','uint8','void',None,0,0),
  (0x012,'shapeSizeOnSpu','uint16','void',None,0,1),
  (0x014,'broadPhaseHandle','struct','void','hkpTypedBroadPhaseHandle',0,0),
  (0x020,'boundingVolumeData','struct','void','hkpCollidableBoundingVolumeData',0,1),
  (0x04c,'allowedPenetrationDepth','real','void',None,0,0),
  (0x050,'collisionEntries','array','void',None,0,1),
]),
'hkpTypedBroadPhaseHandle':(0xc,[
  (0x000,'id','uint32','void',None,0,1),
  (0x004,'type','int8','void',None,0,0),
  (0x005,'ownerOffset','int8','void',None,0,1),
  (0x006,'objectQualityType','int8','void',None,0,0),
  (0x008,'collisionFilterInfo','uint32','void',None,0,0),
]),
'hkpCollidableBoundingVolumeData':(0x2c,[
  (0x000,'min','uint32','void',None,3,0),
  (0x00c,'expansionMin','uint8','void',None,3,0),
  (0x00f,'expansionShift','uint8','void',None,0,0),
  (0x010,'max','uint32','void',None,3,0),
  (0x01c,'expansionMax','uint8','void',None,3,0),
  (0x01f,'padding','uint8','void',None,0,0),
  (0x020,'numChildShapeAabbs','uint16','void',None,0,1),
  (0x022,'capacityChildShapeAabbs','uint16','void',None,0,1),
  (0x024,'childShapeAabbs','pointer','void',None,0,1),
  (0x028,'childShapeKeys','pointer','void',None,0,1),
]),
'hkMultiThreadCheck':(0xc,[
  (0x000,'threadId','uint32','void',None,0,1),
  (0x004,'stackTraceId','int32','void',None,0,1),
  (0x008,'markCount','uint16','void',None,0,1),
  (0x00a,'markBitStack','uint16','void',None,0,1),
]),
'hkpProperty':(0x10,[
  (0x000,'key','uint32','void',None,0,0),
  (0x004,'alignmentPadding','uint32','void',None,0,0),
  (0x008,'value','struct','void','hkpPropertyValue',0,0),
]),
'hkpPropertyValue':(0x8,[
  (0x000,'data','uint64','void',None,0,0),
]),
'hkpMaterial':(0xc,[
  (0x000,'responseType','enum','int8',None,0,0),
  (0x004,'friction','real','void',None,0,0),
  (0x008,'restitution','real','void',None,0,0),
]),
'hkpEntitySmallArraySerializeOverrideType':(0x8,[
  (0x000,'data','pointer','void',None,0,1),
  (0x004,'size','uint16','void',None,0,0),
  (0x006,'capacityAndFlags','uint16','void',None,0,0),
]),
'hkpEntitySpuCollisionCallback':(0x8,[
  (0x000,'util','pointer','void',None,0,1),
  (0x004,'capacity','uint16','void',None,0,1),
  (0x006,'eventFilter','uint8','void',None,0,0),
  (0x007,'userFilter','uint8','void',None,0,0),
]),
'hkpMaxSizeMotion':(0x120,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'type','enum','uint8',None,0,0),
  (0x009,'deactivationIntegrateCounter','uint8','void',None,0,0),
  (0x00a,'deactivationNumInactiveFrames','uint16','void',None,2,0),
  (0x010,'motionState','struct','void','hkMotionState',0,0),
  (0x0c0,'inertiaAndMassInv','vector4','void',None,0,0),
  (0x0d0,'linearVelocity','vector4','void',None,0,0),
  (0x0e0,'angularVelocity','vector4','void',None,0,0),
  (0x0f0,'deactivationRefPosition','vector4','void',None,2,0),
  (0x110,'deactivationRefOrientation','uint32','void',None,2,0),
  (0x118,'savedMotion','pointer','struct','hkpMaxSizeMotion',0,0),
  (0x11c,'savedQualityTypeIndex','uint16','void',None,0,0),
  (0x11e,'gravityFactor','half','void',None,0,0),
]),
'hkMotionState':(0xb0,[
  (0x000,'transform','transform','void',None,0,0),
  (0x040,'sweptTransform','struct','void','hkSweptTransform',0,0),
  (0x090,'deltaAngle','vector4','void',None,0,0),
  (0x0a0,'objectRadius','real','void',None,0,0),
  (0x0a4,'linearDamping','real','void',None,0,0),
  (0x0a8,'angularDamping','real','void',None,0,0),
  (0x0ac,'maxLinearVelocity','uint8','void',None,0,0),
  (0x0ad,'maxAngularVelocity','uint8','void',None,0,0),
  (0x0ae,'deactivationClass','uint8','void',None,0,0),
]),
'hkSweptTransform':(0x50,[
  (0x000,'centerOfMass0','vector4','void',None,0,0),
  (0x010,'centerOfMass1','vector4','void',None,0,0),
  (0x020,'rotation0','quaternion','void',None,0,0),
  (0x030,'rotation1','quaternion','void',None,0,0),
  (0x040,'centerOfMassLocal','vector4','void',None,0,0),
]),
'hkpConvexVerticesShape':(0x70,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'userData','ulong','void',None,0,0),
  (0x00c,'type','enum','uint32',None,0,1),
  (0x010,'radius','real','void',None,0,0),
  (0x020,'aabbHalfExtents','vector4','void',None,0,0),
  (0x030,'aabbCenter','vector4','void',None,0,0),
  (0x040,'rotatedVertices','array','struct','hkpConvexVerticesShapeFourVectors',0,0),
  (0x04c,'numVertices','int32','void',None,0,0),
  (0x050,'convexPiece','pointer','struct','hkpCompressedMeshShapeConvexPiece',0,1),
  (0x054,'planeEquations','array','vector4',None,0,0),
  (0x060,'connectivity','pointer','struct','hkpConvexVerticesConnectivity',0,0),
]),
'hkpConvexVerticesShapeFourVectors':(0x30,[
  (0x000,'x','vector4','void',None,0,0),
  (0x010,'y','vector4','void',None,0,0),
  (0x020,'z','vector4','void',None,0,0),
]),
'hkpListShape':(0x70,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'userData','ulong','void',None,0,0),
  (0x00c,'type','enum','uint32',None,0,1),
  (0x014,'disableWelding','bool','void',None,0,0),
  (0x015,'collectionType','enum','uint8',None,0,0),
  (0x018,'childInfo','array','struct','hkpListShapeChildInfo',0,0),
  (0x024,'flags','uint16','void',None,0,0),
  (0x026,'numDisabledChildren','uint16','void',None,0,0),
  (0x030,'aabbHalfExtents','vector4','void',None,0,0),
  (0x040,'aabbCenter','vector4','void',None,0,0),
  (0x050,'enabledChildren','uint32','void',None,8,0),
]),
'hkpListShapeChildInfo':(0x10,[
  (0x000,'shape','pointer','struct','hkpShape',0,0),
  (0x004,'collisionFilterInfo','uint32','void',None,0,0),
  (0x008,'shapeSize','int32','void',None,0,1),
  (0x00c,'numChildShapes','int32','void',None,0,1),
]),
'hkpConvexListShape':(0x50,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'userData','ulong','void',None,0,0),
  (0x00c,'type','enum','uint32',None,0,1),
  (0x010,'radius','real','void',None,0,0),
  (0x018,'minDistanceToUseConvexHullForGetClosestPoints','real','void',None,0,0),
  (0x020,'aabbHalfExtents','vector4','void',None,0,0),
  (0x030,'aabbCenter','vector4','void',None,0,0),
  (0x040,'useCachedAabb','bool','void',None,0,0),
  (0x044,'childShapes','array','pointer','hkpConvexShape',0,0),
]),
'hkpMoppBvTreeShape':(0x40,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'userData','ulong','void',None,0,0),
  (0x00c,'type','enum','uint32',None,0,1),
  (0x010,'bvTreeType','enum','uint8',None,0,0),
  (0x014,'code','pointer','struct','hkpMoppCode',0,0),
  (0x018,'moppData','pointer','void',None,0,1),
  (0x01c,'moppDataSize','uint32','void',None,0,1),
  (0x020,'codeInfoCopy','vector4','void',None,0,1),
  (0x030,'child','struct','void','hkpSingleShapeContainer',0,0),
  (0x038,'childSize','int32','void',None,0,1),
]),
'hkpSingleShapeContainer':(0x8,[
  (0x004,'childShape','pointer','struct','hkpShape',0,0),
]),
'hkpMoppCode':(0x30,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x010,'info','struct','void','hkpMoppCodeCodeInfo',0,0),
  (0x020,'data','array','uint8',None,0,0),
  (0x02c,'buildType','enum','int8',None,0,0),
]),
'hkpMoppCodeCodeInfo':(0x10,[
  (0x000,'offset','vector4','void',None,0,0),
]),
'hkpExtendedMeshShape':(0xf0,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'userData','ulong','void',None,0,0),
  (0x00c,'type','enum','uint32',None,0,1),
  (0x014,'disableWelding','bool','void',None,0,0),
  (0x015,'collectionType','enum','uint8',None,0,0),
  (0x020,'embeddedTrianglesSubpart','struct','void','hkpExtendedMeshShapeTrianglesSubpart',0,0),
  (0x090,'aabbHalfExtents','vector4','void',None,0,0),
  (0x0a0,'aabbCenter','vector4','void',None,0,0),
  (0x0b0,'materialClass','pointer','void',None,0,1),
  (0x0b4,'numBitsForSubpartIndex','int32','void',None,0,0),
  (0x0b8,'trianglesSubparts','array','struct','hkpExtendedMeshShapeTrianglesSubpart',0,0),
  (0x0c4,'shapesSubparts','array','struct','hkpExtendedMeshShapeShapesSubpart',0,0),
  (0x0d0,'weldingInfo','array','uint16',None,0,0),
  (0x0dc,'weldingType','enum','uint8',None,0,0),
  (0x0e0,'defaultCollisionFilterInfo','uint32','void',None,0,0),
  (0x0e4,'cachedNumChildShapes','int32','void',None,0,0),
  (0x0e8,'triangleRadius','real','void',None,0,0),
  (0x0ec,'padding','int32','void',None,0,1),
]),
'hkpExtendedMeshShapeTrianglesSubpart':(0x70,[
  (0x000,'type','enum','int8',None,0,0),
  (0x001,'materialIndexStridingType','enum','int8',None,0,0),
  (0x002,'materialStriding','int16','void',None,0,1),
  (0x004,'materialIndexBase','pointer','void',None,0,1),
  (0x008,'materialIndexStriding','uint16','void',None,0,0),
  (0x00a,'numMaterials','uint16','void',None,0,0),
  (0x00c,'materialBase','pointer','void',None,0,1),
  (0x010,'userData','ulong','void',None,0,0),
  (0x014,'numTriangleShapes','int32','void',None,0,0),
  (0x018,'vertexBase','pointer','void',None,0,1),
  (0x01c,'numVertices','int32','void',None,0,0),
  (0x020,'indexBase','pointer','void',None,0,1),
  (0x024,'vertexStriding','uint16','void',None,0,0),
  (0x028,'triangleOffset','int32','void',None,0,0),
  (0x02c,'indexStriding','uint16','void',None,0,0),
  (0x02e,'stridingType','enum','int8',None,0,0),
  (0x02f,'flipAlternateTriangles','int8','void',None,0,0),
  (0x030,'extrusion','vector4','void',None,0,0),
  (0x040,'transform','qstransform','void',None,0,0),
]),
'hkpExtendedMeshShapeShapesSubpart':(0x40,[
  (0x000,'type','enum','int8',None,0,0),
  (0x001,'materialIndexStridingType','enum','int8',None,0,0),
  (0x002,'materialStriding','int16','void',None,0,1),
  (0x004,'materialIndexBase','pointer','void',None,0,1),
  (0x008,'materialIndexStriding','uint16','void',None,0,0),
  (0x00a,'numMaterials','uint16','void',None,0,0),
  (0x00c,'materialBase','pointer','void',None,0,1),
  (0x010,'userData','ulong','void',None,0,0),
  (0x014,'childShapes','array','pointer','hkpConvexShape',0,0),
  (0x020,'rotation','quaternion','void',None,0,0),
  (0x030,'translation','vector4','void',None,0,0),
]),
'hkpBoxShape':(0x30,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'userData','ulong','void',None,0,0),
  (0x00c,'type','enum','uint32',None,0,1),
  (0x010,'radius','real','void',None,0,0),
  (0x020,'halfExtents','vector4','void',None,0,0),
]),
'hkpConvexTranslateShape':(0x30,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'userData','ulong','void',None,0,0),
  (0x00c,'type','enum','uint32',None,0,1),
  (0x010,'radius','real','void',None,0,0),
  (0x014,'childShape','struct','void','hkpSingleShapeContainer',0,0),
  (0x01c,'childShapeSize','int32','void',None,0,1),
  (0x020,'translation','vector4','void',None,0,0),
]),
'hkpConvexTransformShape':(0x60,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'userData','ulong','void',None,0,0),
  (0x00c,'type','enum','uint32',None,0,1),
  (0x010,'radius','real','void',None,0,0),
  (0x014,'childShape','struct','void','hkpSingleShapeContainer',0,0),
  (0x01c,'childShapeSize','int32','void',None,0,1),
  (0x020,'transform','transform','void',None,0,0),
]),
'hkpConvexVerticesConnectivity':(0x20,[
  (0x004,'memSizeAndFlags','uint16','void',None,0,1),
  (0x006,'referenceCount','int16','void',None,0,1),
  (0x008,'vertexIndices','array','uint16',None,0,0),
  (0x014,'numVerticesPerFace','array','uint8',None,0,0),
]),
}
# Class signatures as they stand in the files (section __classnames__).
SIG={'hkClass':0x14425E51,'hkClassMember':0x4A986551,'hkClassEnum':0x8A3609CF,'hkClassEnumItem':0xCE6F8A6C}
ALWAYS=['hkClass','hkClassMember','hkClassEnum','hkClassEnumItem']
VERSION=b'hk_2010.1.0-r1\0\xff'
FMT={'bool':'>B','char':'>b','int8':'>b','uint8':'>B','int16':'>h','uint16':'>H','int32':'>i','uint32':'>I','int64':'>q','uint64':'>Q','real':'>I','ulong':'>I','half':'>H'}
SZ={'bool':1,'char':1,'int8':1,'uint8':1,'int16':2,'uint16':2,'int32':4,'uint32':4,'int64':8,'uint64':8,'real':4,'vector4':16,'quaternion':16,'matrix3':48,'rotation':48,'qstransform':48,'matrix4':64,'transform':64,'pointer':4,'functionpointer':4,'array':12,'simplearray':8,'ulong':4,'half':2,'stringptr':4,'cstring':4}
VEC={'vector4':4,'quaternion':4,'matrix3':12,'rotation':12,'qstransform':12,'matrix4':16,'transform':16}

class F(float):
    """a float that keeps its exact 32 bits (-0.0, NaN bits)"""
    __slots__=('bits',)
    def __new__(c,bits):
        s=float.__new__(c,struct.unpack('>f',struct.pack('>I',bits))[0]); s.bits=bits; return s
def fbits(v):
    if isinstance(v,F): return v.bits
    return struct.unpack('>I',struct.pack('>f',float(v)))[0]
def esize(t,k):
    return LAYOUT[k][0] if t=='struct' else SZ[t]

class Obj:
    """one Havok object or struct: o['member'], o['a.b.c'] reads through structs; o.cls = class name"""
    def __init__(s,cls,f=None): s.cls=cls; s.f=f if f is not None else {}; s.off=None
    def __getitem__(s,k):
        o=s
        for p in k.split('.'): o=o.f[p]
        return o
    def __setitem__(s,k,v):
        p=k.split('.'); o=s
        for q in p[:-1]: o=o.f[q]
        assert p[-1] in o.f,(o.cls,k); o.f[p[-1]]=v
    def __repr__(s): return '<%s%s>'%(s.cls,' @%x'%s.off if s.off is not None else '')

class Pack:
    def __init__(s,root): s.root=root; s.sig=dict(SIG); s.version=VERSION+b'\0\0\0\0\xff\xff\xff\xff'
    @property
    def systems(s): return s.root['systems']
    def bodies(s): return [b for y in s.systems for b in y['rigidBodies']]

def load(path_or_bytes):
    d=path_or_bytes if isinstance(path_or_bytes,(bytes,bytearray)) else open(path_or_bytes,'rb').read()
    h=struct.unpack('>8I',d[:32]); assert h[0]==0x57E0E057 and h[1]==0x10C0C010,'not a Havok packfile'
    assert h[2:]==(0,7,0x04000101,3,2,0) and struct.unpack('>2I',d[32:40])==(0,0x4B),'header differs'
    if d[40:56]!=VERSION: raise ValueError('other Havok version: '+d[40:56].split(b'\0')[0].decode('latin1')+' (cars/missile.hkx of 2010 is 7.0.0: other layouts, not used by the game)')
    S={}
    for i in range(3):
        o=0x40+0x30*i; S[d[o:o+0x13].split(b'\0')[0].decode()]=struct.unpack('>7I',d[o+0x14:o+0x30])
    P=Pack(None); P.version=d[40:64]; a,n=S['__classnames__'][:2]; cn=d[a:a+n]; o=0; N={}; P.names=[]
    while o+5<len(cn) and cn[o:o+4]!=b'\xff'*4:
        e=cn.index(b'\0',o+5); nm=cn[o+5:e].decode(); assert cn[o+4]==9; N[o+5]=nm; P.sig[nm]=int.from_bytes(cn[o:o+4],'big'); P.names.append(nm); o=e+1
    a,lo,gl,vi,ex,im,en=S['__data__']; D=d[a:a+lo]
    def fix(x,y,k):
        out=[]
        for o in range(a+x,a+y-4*k+1,4*k):
            t=struct.unpack('>%dI'%k,d[o:o+4*k])
            if t[0]!=0xffffffff: out.append(t)
        return out
    L=dict(fix(lo,gl,2)); G={f:t for f,s,t in fix(gl,vi,3)}; V={o:N[c] for o,s,c in fix(vi,ex,3)}
    used=bytearray(len(D)); objs={}
    def val(t,sub,k,o):
        if t in FMT:
            v=struct.unpack_from(FMT[t],D,o)[0]; used[o:o+SZ[t]]=b'\1'*SZ[t]
            return F(v) if t=='real' else v
        if t in VEC:
            used[o:o+4*VEC[t]]=b'\1'*(4*VEC[t]); return [F(x) for x in struct.unpack_from('>%dI'%VEC[t],D,o)]
        if t in('enum','flags'): return val(sub,None,None,o)
        if t=='struct': return st(k,o)
        if t in('pointer','functionpointer'):
            used[o:o+4]=b'\1\1\1\1'
            assert D[o:o+4]==b'\0\0\0\0' and o not in L,hex(o)
            return ob(G[o]) if o in G else None
        if t in('stringptr','cstring'):
            used[o:o+4]=b'\1\1\1\1'; assert D[o:o+4]==b'\0\0\0\0'
            if o not in L: return None
            q=L[o]; e=D.index(b'\0',q); used[q:e+1]=b'\1'*(e+1-q); return D[q:e].decode('latin1')
        if t=='array':
            used[o:o+12]=b'\1'*12; p,n,c=struct.unpack_from('>3I',D,o); assert p==0 and c==(n|0x80000000),(hex(o),p,n,hex(c))
            if not n: assert o not in L; return []
            q=L[o]; z=esize(sub,k); return [val(sub,None,k,q+z*i) for i in range(n)]
        raise Exception('type '+t)
    def st(k,o):
        s=Obj(k)
        for off,name,t,sub,kc,n,ign in LAYOUT[k][1]:
            tt=sub if t in('enum','flags') else t
            s.f[name]=[val(tt,sub,kc,o+off+i*esize(tt,kc)) for i in range(n)] if n else val(tt,sub,kc,o+off)
        return s
    def ob(o):
        if o in objs: return objs[o]
        k=V[o]; s=Obj(k); objs[o]=s; used[o:o+4]=b'\1\1\1\1'; assert D[o:o+4]==b'\0\0\0\0'
        s.f=st(k,o).f; s.off=o; return s
    P.root=ob(0); assert set(objs)==set(V),'objects that nothing points to'
    P.loose=[i for i in range(len(D)) if not used[i] and D[i]]       # bytes that are no member and not zero (never seen)
    P.lists=(sorted(L.items()),sorted(G.items()),sorted(V.items())); P.size=len(D)
    return P

def save(P):
    out=bytearray(); L=[]; G=[]; V=[]; place={}; todo=[]
    def al(n):
        while len(out)%n: out.append(0)
    def put(o,t,sub,k,v,later):
        if t in FMT: struct.pack_into(FMT[t],out,o,fbits(v) if t=='real' else v)
        elif t in VEC: struct.pack_into('>%dI'%VEC[t],out,o,*[fbits(x) for x in v])
        elif t in('enum','flags'): put(o,sub,None,None,v,later)
        elif t=='struct': stp(o,k,v,later)
        elif t in('pointer','functionpointer'):
            if v is not None: G.append((o,v))
        elif t in('stringptr','cstring'):
            if v is not None: later.append((o,'str',None,None,v))
        elif t=='array':
            struct.pack_into('>3I',out,o,0,len(v),len(v)|0x80000000)
            if v: later.append((o,'arr',sub,k,v))
        else: raise Exception(t)
    def stp(o,k,s,later):
        for off,name,t,sub,kc,n,ign in LAYOUT[k][1]:
            tt=sub if t in('enum','flags') else t; v=s.f[name]
            if n:
                for i in range(n): put(o+off+i*esize(tt,kc),tt,sub,kc,v[i],later)
            else: put(o+off,tt,sub,kc,v,later)
    def rest(later):
        for o,w,sub,k,v in later:
            al(16); L.append((o,len(out)))
            if w=='str': out.extend(v.encode('latin1')+b'\0'); continue
            z=esize(sub,k); b=len(out); out.extend(bytes(z*len(v))); l2=[]
            for i,x in enumerate(v): put(b+z*i,sub,None,k,x,l2)
            rest(l2)
    def emit(s):
        if id(s) in place: return
        al(16); o=len(out); place[id(s)]=o; V.append((o,s.cls)); g0=len(G)
        out.extend(bytes(LAYOUT[s.cls][0])); l=[]; stp(o,s.cls,s,l); rest(l)
        for f,t in sorted(G[g0:],key=lambda x:x[0]): emit(t)
    emit(P.root); al(16)
    names=list(ALWAYS)
    for o,c in V:
        if c not in names: names.append(c)
    cn=bytearray(); at={}
    for n in names: cn+=struct.pack('>IB',P.sig[n],9); at[n]=len(cn); cn+=n.encode()+b'\0'
    pad=lambda b: b.extend(b'\xff'*(-len(b)%16))
    pad(cn); lf=bytearray(); gf=bytearray(); vf=bytearray()
    for f,t in sorted(L): lf+=struct.pack('>2I',f,t)
    for f,t in sorted(((f,place[id(t)]) for f,t in G)): gf+=struct.pack('>3I',f,2,t)
    for o,c in V: vf+=struct.pack('>3I',o,0,at[c])
    for b in(lf,gf,vf): pad(b)
    h=struct.pack('>8I',0x57E0E057,0x10C0C010,0,7,0x04000101,3,2,0)+struct.pack('>2I',0,at[P.root.cls])+P.version
    a0=0x40+3*0x30; a2=a0+len(cn)
    def sec(n,a,*r): return n.encode().ljust(0x13,b'\0')+b'\xff'+struct.pack('>7I',a,*r)
    q=len(out); l1=q+len(lf); l2=l1+len(gf); l3=l2+len(vf)
    h+=sec('__classnames__',a0,*[len(cn)]*6)+sec('__types__',a2,*[0]*6)+sec('__data__',a2,q,l1,l2,l3,l3,l3)
    return bytes(h+cn+out+lf+gf+vf)
# --- making objects --------------------------------------------------------------------------------------------------------------------------------------
def f32(x): return struct.unpack('>f',struct.pack('>f',x))[0]
def blank(cls):
    """object with every member zero / empty / null"""
    s=Obj(cls)
    def z(t,sub,kc):
        if t in('enum','flags'): t=sub
        if t in FMT: return F(0) if t=='real' else 0
        if t in VEC: return [F(0)]*VEC[t]
        if t=='struct': return blank(kc)
        if t=='array': return []
        return None
    for off,name,t,sub,kc,n,ign in LAYOUT[cls][1]: s.f[name]=[z(t,sub,kc) for _ in range(n)] if n else z(t,sub,kc)
    return s
def make_hull(points,planes=None,radius=0.25):
    """hkpConvexVerticesShape from its corner points (points inside the hull are dropped unless planes are given)"""
    import hkx_hull as HH
    if planes is None:
        V,T,planes=HH.hull(points); points=[tuple(f32(x) for x in v) for v in V]
        planes=[q[:3]+(-max(sum(q[k]*v[k] for k in range(3)) for v in points),) for q in planes]
    s=blank('hkpConvexVerticesShape'); s['radius']=radius; n=len(points)
    lo=[min(p[k] for p in points) for k in range(3)]; hi=[max(p[k] for p in points) for k in range(3)]
    s['aabbHalfExtents']=[f32(f32(hi[k]-lo[k])*.5) for k in range(3)]+[0.]; s['aabbCenter']=[f32(f32(hi[k]+lo[k])*.5) for k in range(3)]+[0.]
    p=list(points)+[points[-1]]*(-n%4)
    for i in range(0,len(p),4):
        g=blank('hkpConvexVerticesShapeFourVectors')
        for k,a in enumerate('xyz'): g[a]=[q[k] for q in p[i:i+4]]
        s['rotatedVertices'].append(g)
    s['numVertices']=n; s['planeEquations']=[list(q) for q in planes]; return s
def make_list(hulls):
    s=blank('hkpListShape'); lo=[1e9]*3; hi=[-1e9]*3
    for h in hulls:
        c=blank('hkpListShapeChildInfo'); c['shape']=h; s['childInfo'].append(c); r=float(h['radius'])
        for k in range(3):
            a,b=float(h['aabbCenter'][k]),float(h['aabbHalfExtents'][k]); lo[k]=min(lo[k],f32(f32(a-b)-r)); hi[k]=max(hi[k],f32(f32(a+b)+r))
    s['aabbHalfExtents']=[f32(f32(hi[k]-lo[k])*.5) for k in range(3)]+[.25]; s['aabbCenter']=[f32(f32(hi[k]+lo[k])*.5) for k in range(3)]+[1.]
    s['enabledChildren']=[0xffffffff]*8; return s
def object_radius(s):
    """longer corner vector of the box, a hull's box grown by its radius (32-bit steps in Havok's order: bit for bit what the shipped files hold)"""
    g=float(s['radius']) if s.cls=='hkpConvexVerticesShape' else 0.; best=0
    for sg in(-1,1):
        x,y,z=[f32(v*v) for v in(f32(float(s['aabbCenter'][k])+sg*f32(float(s['aabbHalfExtents'][k])+g)) for k in range(3))]; best=max(best,f32(math.sqrt(f32(f32(x+y)+z))))
    return best
MATERIAL={'car':0x005B0404,'bullet':0x005C0404,'tankcar':0x005D0404,'towtruck':0x005E0404,'none':0xFFF00404,'crush':0xFFF00004,'list':0}
def make_body(shape,number,leaf=None,material=None,keyframed=False):
    """hkpRigidBody the way all cars have it. leaf = property 2 = offset of the matching collision leaf in the .ngp (link() sets it later)"""
    one=shape.cls=='hkpConvexVerticesShape'; b=blank('hkpRigidBody'); c=b['collidable']; c['shape']=shape; c['shapeKey']=0xffffffff
    h=c['broadPhaseHandle']; h['type']=1; h['objectQualityType']=4 if keyframed else 2; h['collisionFilterInfo']=4 if keyframed else 2 if one else 0; c['allowedPenetrationDepth']=.1
    m=b['material']; m['responseType']=1; m['friction']=.5; m['restitution']=.4; b['damageMultiplier']=1.
    b['storageIndex']=0xffff; b['uid']=b['npData']=0xffffffff; b['contactPointCallbackDelay']=0xffff if keyframed else 0; b['numShapeKeysInContactPointProperties']=0 if one else 1
    b['spuCollisionCallback.eventFilter']=3; b['spuCollisionCallback.userFilter']=1
    m=b['motion']; m['type']=4 if keyframed else 2; m['deactivationIntegrateCounter']=15; m['deactivationNumInactiveFrames']=[0xc000,0xc000]; m['gravityFactor']=16256
    m['inertiaAndMassInv']=[0.]*4 if keyframed else [1.]*4
    t=m['motionState']; t['transform']=[1.,0.,0.,0., 0.,1.,0.,0., 0.,0.,1.,0., 0.,0.,0.,0.]
    for k in('rotation0','rotation1'): t['sweptTransform.'+k]=[0.,0.,0.,1.]
    t['objectRadius']=object_radius(shape); t['angularDamping']=.05; t['maxLinearVelocity']=t['maxAngularVelocity']=255 if keyframed else 127; t['deactivationClass']=2
    if material is None: material='list' if not one else {49:'none',50:'none',971:'crush'}.get(number,'car')
    if leaf is not None: b['properties'].append(prop(2,leaf))
    b['properties'].append(prop(3,(MATERIAL.get(material,material))<<32|number)); return b
def prop(key,value):
    q=blank('hkpProperty'); q['key']=key; q['value.data']=value; return q
def make_file(systems):
    """[(number, [bodies])] -> Pack"""
    r=blank('hkpPhysicsData')
    for num,bodies in systems:
        y=blank('hkpPhysicsSystem'); y['userData']=num; y['active']=1; y['rigidBodies']=list(bodies); r['systems'].append(y)
    P=Pack(r); P.sig.update(SIGS); P.loose=[]; return P
SIGS={'hkpPhysicsData':0xC2A461E4,'hkpPhysicsSystem':0xFF724C17,'hkpRigidBody':0x6C51B91D,'hkpConvexVerticesShape':0x4E8AB2B7,'hkpListShape':0xA1937CBD,'hkpMoppBvTreeShape':0x90B29D39,'hkpMoppCode':0x924C2661,'hkpExtendedMeshShape':0x177114A2,'hkpConvexListShape':0x450B26E8}
def points(h): return [(float(g['x'][i]),float(g['y'][i]),float(g['z'][i])) for g in h['rotatedVertices'] for i in range(4)][:h['numVertices']]
def hulls(s):
    """all convex hulls of a shape"""
    if s is None: return []
    if s.cls=='hkpConvexVerticesShape': return [s]
    if s.cls=='hkpListShape': return [h for c in s['childInfo'] for h in hulls(c['shape'])]
    if s.cls=='hkpConvexListShape': return [h for c in s['childShapes'] for h in hulls(c)]
    if s.cls=='hkpMoppBvTreeShape': return hulls(s['child.childShape'])
    return []
def inertia(hs,mass=1.):
    """(volume, middle, [Ixx,Iyy,Izz] about the middle) of hulls as solid bodies of one density, without the radius"""
    import hkx_hull as HH
    vol=0; C=[0.]*3; S=[0.]*3
    for h in hs:
        P,T,_=HH.hull(points(h) if isinstance(h,Obj) else h,1e-5)
        for t in T:
            a,b,c=(P[i] for i in t); v=HH.dot(a,HH.cross(b,c))/6; vol+=v
            for k in range(3): C[k]+=v*(a[k]+b[k]+c[k])/4; S[k]+=v*(a[k]**2+b[k]**2+c[k]**2+a[k]*b[k]+b[k]*c[k]+c[k]*a[k])/10
    C=[x/vol for x in C]; S=[S[k]/vol-C[k]**2 for k in range(3)]
    return vol,C,[mass*(S[1]+S[2]),mass*(S[0]+S[2]),mass*(S[0]+S[1])]
def game_inertia(h,mass=1.,r=.25):
    """the one number the game uses for all three axes of a car with one hull (0x94040 -> 0xBCBFC0 -> 0xBC6C00, then 0xB35238 = largest axis). Equal to the running game to 6 digits for 6 cars"""
    import hkx_hull as HH
    p=points(h) if isinstance(h,Obj) else h; V,C,I=inertia([p]); W,T,_=HH.hull(p,1e-5)
    A=sum(math.dist(HH.cross(HH.sub(W[t[1]],W[t[0]]),HH.sub(W[t[2]],W[t[0]])),(0,0,0))/2 for t in T); E=r*A+4/3*math.pi*r**3; return mass*max(I)*(1+E/(V+E))
# CrushSp: 56 points of muscle.hkx, each as a share of the own hull's box (0 = middle, 1 = side); see hkx.md 2
def crush_points(own):
    """points of the 971 body for a car with these own points: the lozenge of the muscle car, scaled with the box of the own hull"""
    P=load(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../x/hkx_all/rcars/muscle.hkx')); S={y['userData']:points(y['rigidBodies'][0]['collidable.shape']) for y in P.systems}
    box=lambda q:[((max(p[k] for p in q)+min(p[k] for p in q))/2,(max(p[k] for p in q)-min(p[k] for p in q))/2) for k in range(3)]
    a,b=box(S[910]),box(own); return [tuple(b[k][0]+(p[k]-a[k][0])/a[k][1]*b[k][1] for k in range(3)) for p in S[971]]
def link(P,ngp):
    """sets property 2 of every one-hull body to the place of the collision leaf with the same number in this .ngp; returns [(number, old, new)]"""
    import hkx_col as CC
    n=CC.N(ngp); at={}; R=[]
    for e in CC.entries(n):
        if n.u8(e)==4 and n.rel(e+8):
            for L in CC.leaves(n,n.rel(e+8)):
                if 'other' not in L: at.setdefault(L['num'],[]).append(L['at'])
    for y in P.systems:
        L=at.get(y['userData'],[]); i=0
        for b in y['rigidBodies']:
            q=[p for p in b['properties'] if p['key']==2]
            if not q and b['collidable.shape'].cls!='hkpConvexVerticesShape': continue
            old=q[0]['value.data'] if q else None
            if i<len(L):
                if q: q[0]['value.data']=(old>>32<<32)|L[i]
                else: b['properties'].insert(0,prop(2,L[i]))
                R.append((y['userData'],old,L[i])); i+=1
            else:
                if q: b['properties'].remove(q[0])
                R.append((y['userData'],old,None))
    return R
# --- spec (json) -> file ---------------------------------------------------------------------------------------------------------------------------------
# { "type": 910,                     number of the car
#   "body":  SHAPE,                  own body
#   "wreck": SHAPE or "body",        49 (default "body")
#   "crush": SHAPE, "auto", null     971 (default "auto" = lozenge scaled to the car)
#   "more":  [{"number": 970, "shape": SHAPE, "keyframed": true}],
#   "material": "car" | "bullet" | "tankcar" | "towtruck" | number,      "ngp": "file.ngp" (sets property 2) }
#   "block": "file.bin" (also writes the matching collision of the .ngp, see write_block)
# SHAPE = {"cage": {...}} | {"points":[[x,y,z],..]} | {"box":[x0,x1,y0,y1,z0,z1]} | {"hulls":[SHAPE,..]} | {"obj":"file.obj"}  each with optional "mirror": true (points = right half only),
#         "max": 20 (points), "symmetric": true (default), "move":[..], "scale":[..]
# cage = the pattern of the shipped cars (muscle, classic, crimson, esport, hearse, ambu, limo ...: 20 points, front and rear corners cut off so that the car slides along walls):
#   {"front":[x,y,top,bottom], "front_axle":[x,y,top,bottom], "roof_front":[x,y,z], "roof_rear":[x,y,z], "rear_axle":[x,y,top,bottom], "rear":[x,y,top,bottom]}   x = half width
# feet; x right, y forward, z up; origin = origin of the model
def shape_points(q,base='.'):
    if 'hulls' in q: return [p for x in q['hulls'] for p in shape_points(x,base)]
    if 'cage' in q:
        p=[]
        for k in('front','front_axle','roof_front','roof_rear','rear_axle','rear'):
            c=q['cage'][k]; p+=[(sg*c[0],c[1],z) for z in c[2:] for sg in(1,-1)]
        q={k:v for k,v in q.items() if k!='cage'}; q['points']=p
    if 'box' in q: b=q['box']; p=[(b[i],b[2+j],b[4+k]) for i in(0,1) for j in(0,1) for k in(0,1)]
    elif 'obj' in q: p=[tuple(float(x) for x in l.split()[1:4]) for l in open(os.path.join(base,q['obj'])) if l.startswith('v ')]
    else: p=[tuple(x) for x in q['points']]
    if q.get('mirror'): p=p+[(-v[0],v[1],v[2]) for v in p if v[0]]
    s,m=q.get('scale',[1,1,1]),q.get('move',[0,0,0]); p=[tuple(v[k]*s[k]+m[k] for k in range(3)) for v in p]
    if 'max' in q:
        import hkx_hull as HH
        p=HH.reduce(p,q['max'],q.get('symmetric',True))
    return [p]
def make_car(spec,base='.'):
    t=spec['type']; own=shape_points(spec['body'],base); wreck=spec.get('wreck','body'); wreck=own if wreck=='body' else shape_points(wreck,base) if wreck else None
    cr=spec.get('crush','auto'); cr=None if cr is None else [crush_points([p for h in own for p in h])] if cr=='auto' else shape_points(cr,base)
    mk=lambda P:make_hull(P[0]) if len(P)==1 else make_list([make_hull(p) for p in P])
    S=[(t,[make_body(mk(own),t,0 if len(own)==1 else None,spec.get('material') if len(own)==1 else None)])]
    if wreck: S.append((49,[make_body(mk(wreck),49,0 if len(wreck)==1 else None)]))
    if cr: S.append((971,[make_body(mk(cr),971,0)]))
    for x in spec.get('more',[]): p=shape_points(x['shape'],base); S.append((x['number'],[make_body(mk(p),x['number'],0 if len(p)==1 else None,x.get('material'),x.get('keyframed',False))]))
    P=make_file(S)
    if spec.get('ngp'): link(P,os.path.join(base,spec['ngp']))
    return P
def write_block(P,path):
    """the game's own collision (what weapons hit) for the hulls of P, as bytes for the .ngp + a list where its parts are. The .ngp builder puts the bytes at a 16-aligned place A and then sets, for the
    exported entry with that id: relptr at entry+8 = A + group - (entry+8); link() afterwards sets property 2 of the .hkx to A + leaf. Everything inside is self-relative."""
    import hkx_hull as HH
    parts=[]
    for y in P.systems:
        for b in y['rigidBodies']:
            hs=[HH.hull(points(h),1e-5)[:2] for h in hulls(b['collidable.shape'])]
            m=[q['value.data']>>48 for q in b['properties'] if q['key']==3]; parts.append((y['userData'],hs,m[0] if m and m[0] not in(0,0xfff0) else 0x5b,None))
    B,R=HH.hd_block(parts); open(path,'wb').write(B); L={}
    for num,hs,_,_ in parts:
        v=[q for V,T in hs for q in V]; lo=[min(q[k] for q in v) for k in range(3)]; hi=[max(q[k] for q in v) for k in range(3)]; c=[(lo[k]+hi[k])/2 for k in range(3)]
        L[num]={'group':R[num][0],'leaves':R[num][1],'sphere_of_the_hull':[round(x,4) for x in c]+[round(max(math.dist(q,c) for q in v),4)]}
    json.dump({'bytes':len(B),'align':16,'entries':L},open(path+'.json','w'),indent=1); return B,L
# --- output ------------------------------------------------------------------------------------------------------------------------------------------------
MOTION={0:'invalid',1:'dynamic',2:'sphere inertia',3:'box inertia',4:'keyframed',5:'fixed'}
def text(s,v=False,ind='      '):
    if s is None: return ['-']
    if s.cls=='hkpConvexVerticesShape':
        c,h=s['aabbCenter'],s['aabbHalfExtents']; r=['hull %d points %d planes  x %.2f..%.2f  y %.2f..%.2f  z %.2f..%.2f  radius %g%s'%(s['numVertices'],len(s['planeEquations']),c[0]-h[0],c[0]+h[0],c[1]-h[1],c[1]+h[1],c[2]-h[2],c[2]+h[2],s['radius'],'  userData %d'%s['userData'] if s['userData'] else '')]
        if v: r+=[ind+'  point %2d  %9.4f %9.4f %9.4f'%((i,)+p) for i,p in enumerate(points(s))]+[ind+'  plane %2d  %8.5f %8.5f %8.5f  %9.4f'%((i,)+tuple(p)) for i,p in enumerate(s['planeEquations'])]
        return r
    if s.cls in('hkpListShape','hkpConvexListShape'):
        ch=[c['shape'] for c in s['childInfo']] if s.cls=='hkpListShape' else s['childShapes']; r=['%s of %d'%('list' if s.cls=='hkpListShape' else 'convex list',len(ch))]
        for c in ch: r+=[ind+'  '+x for x in text(c,v,ind)]
        return r
    if s.cls=='hkpMoppBvTreeShape': return ['mopp tree %d bytes over: '%len(s['code.data'])+text(s['child.childShape'],v,ind)[0]]
    if s.cls=='hkpExtendedMeshShape':
        c,h=s['aabbCenter'],s['aabbHalfExtents']; return ['mesh %s triangles  x %.2f..%.2f  y %.2f..%.2f  z %.2f..%.2f'%('+'.join('%d'%t['numTriangleShapes'] for t in s['trianglesSubparts']),c[0]-h[0],c[0]+h[0],c[1]-h[1],c[1]+h[1],c[2]-h[2],c[2]+h[2])]
    return [s.cls]
def dump(P,v=False):
    for y in P.systems:
        n=y['userData']; print('system %d%s'%(n,{49:' (wreck)',50:' (wreck of the trailer)',971:' (CrushSp: body while the car is being crushed)'}.get(n,' (own body)' if 900<=n<=924 else '')))
        for b in y['rigidBodies']:
            m=b['motion']; t=text(b['collidable.shape'],v); print('   body: %s, quality %d, filter %X, object radius %.3f, properties %s'%(MOTION.get(m['type']),b['collidable.broadPhaseHandle.objectQualityType'],b['collidable.broadPhaseHandle.collisionFilterInfo'],m['motionState.objectRadius'],
                ', '.join('leaf in the .ngp %X'%p['value.data'] if p['key']==2 else 'material/attributes %08X number %d'%(p['value.data']>>32,p['value.data']&0xffffffff) if p['key']==3 else 'key %d = %X'%(p['key'],p['value.data']) for p in b['properties'])))
            print('      '+t[0]); [print(x) for x in t[1:]]
            hs=hulls(b['collidable.shape'])
            if hs and 900<=n<=924: V,C,I=inertia(hs); print('      volume %.0f cubic feet, middle of it (%.2f %.2f %.2f), inertia per mass: pitch %.1f roll %.1f yaw %.1f%s'%(V,*C,*I,'; the game uses %.2f x mass for all axes'%game_inertia(hs[0]) if len(hs)==1 else ''))
def full(o,ind=0,seen=None):
    seen=set() if seen is None else seen
    for k,v in o.f.items():
        for i,x in enumerate(v if isinstance(v,list) and v and isinstance(v[0],Obj) else [v]):
            nm=k+('[%d]'%i if isinstance(v,list) and v and isinstance(v[0],Obj) else '')
            if isinstance(x,Obj):
                print('  '*ind+nm+' : '+repr(x))
                if id(x) not in seen: seen.add(id(x)); full(x,ind+1,seen)
            else: print('  '*ind+nm+' = '+(' '.join('%g'%y if isinstance(y,float) else str(y) for y in x) if isinstance(x,list) else '%g'%x if isinstance(x,float) else '0x%X'%x if isinstance(x,int) and x>4096 else str(x)))
def obj(P,out):
    import hkx_hull as HH
    b0=1; w=open(out,'w'); w.write('# x right, y forward, z up, feet\n')
    for y in P.systems:
        for i,b in enumerate(y['rigidBodies']):
            for j,h in enumerate(hulls(b['collidable.shape'])):
                V,T,_=HH.hull(points(h),1e-5); w.write('o s%d_b%d_h%d\n'%(y['userData'],i,j)+''.join('v %.6f %.6f %.6f\n'%v for v in V)+''.join('f %d %d %d\n'%tuple(b0+k for k in t) for t in T)); b0+=len(V)
    w.close()
def rescale(P,s,d=(0,0,0)):
    """a new Pack: all hulls scaled and moved, everything else kept"""
    def sh(x):
        if x.cls=='hkpConvexVerticesShape': h=make_hull([tuple(p[k]*s[k]+d[k] for k in range(3)) for p in points(x)],radius=float(x['radius'])); h['userData']=x['userData']; return h
        if x.cls=='hkpListShape': return make_list([sh(c['shape']) for c in x['childInfo']])
        raise ValueError(x.cls+': only hulls can be scaled')
    for b in P.bodies(): n=sh(b['collidable.shape']); b['collidable.shape']=n; b['motion.motionState.objectRadius']=object_radius(n)
    return P
def regen(p):
    """the proof for make_*: a shipped file made again from nothing but its points, planes, numbers and property values; compared byte for byte"""
    d=open(p,'rb').read(); P=load(d); S=[]
    for y in P.systems:
        B=[]
        for b in y['rigidBodies']:
            s=b['collidable.shape']
            if s.cls=='hkpConvexVerticesShape': q=make_hull(points(s),s['planeEquations'])
            elif s.cls=='hkpListShape' and all(c['shape'].cls=='hkpConvexVerticesShape' for c in s['childInfo']):
                q=[make_hull(points(c['shape']),c['shape']['planeEquations']) for c in s['childInfo']]
                for h,c in zip(q,s['childInfo']): h['userData']=c['shape']['userData']
                q=make_list(q)
            else: return None
            pr={x['key']:x for x in b['properties']}; n=make_body(q,y['userData'],pr[2]['value.data'] if 2 in pr else None,pr[3]['value.data']>>32)
            for x,z in zip(n['properties'],b['properties']): x['alignmentPadding']=z['alignmentPadding']       # uninitialised bytes in the shipped files
            n['motion.savedQualityTypeIndex']=b['motion.savedQualityTypeIndex']; B.append(n)
        S.append((y['userData'],B))
    N=make_file(S); e=save(N); return [i for i in range(max(len(d),len(e))) if i>=len(d) or i>=len(e) or d[i]!=e[i]],P,N
if __name__=='__main__':
    c=sys.argv[1] if len(sys.argv)>1 else ''; A=sys.argv[2:]; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
    if c=='test':
        bad=0
        for p in A:
            d=open(p,'rb').read()
            try: P=load(d)
            except ValueError as x: print(p,x); continue
            e=save(P)
            if d!=e or P.loose:
                bad+=1; k=next((i for i in range(min(len(d),len(e))) if d[i]!=e[i]),None); print('DIFF',p,len(d),len(e),'first at',hex(k) if k is not None else None,'loose',[hex(x) for x in P.loose[:20]])
        print('%d files, %d differ'%(len(A),bad))
    elif c=='regen':
        ok=0
        for p in A:
            try: r=regen(p)
            except ValueError as x: print(p,x); continue
            if r is None: print(p,'has mesh shapes: skipped'); continue
            ok+=not r[0]
            if r[0]: print(p,'%d bytes differ, first at %X'%(len(r[0]),r[0][0]))
        print('%d of %d files made again byte for byte'%(ok,len(A)))
    elif c=='dump': [(print('==',p),dump(load(p),'-v' in A)) for p in A if p!='-v']
    elif c=='full': full(load(A[0]).root)
    elif c=='obj': obj(load(A[0]),A[1])
    elif c in('new','scale','link'):
        if c=='new':
            J=json.load(open(A[1])); base=os.path.dirname(os.path.abspath(A[1])); P=make_car(J,base); out=A[0]
            if J.get('block'): B,L=write_block(P,os.path.join(base,J['block'])); print('collision for the .ngp:',os.path.join(base,J['block']),len(B),'bytes',L)
        elif c=='scale': n=[float(x) for x in A[2:]]; P=rescale(load(A[0]),n[:3],n[3:6] or (0,0,0)); out=A[1]
        else:
            P=load(A[0]); out=A[2]
            for num,old,new in link(P,A[1]): print('system %d: leaf %s -> %s'%(num,'-' if old is None else '%X'%old,'none in this .ngp: property 2 left out' if new is None else '%X'%new))
        b=save(P); assert save(load(b))==b; open(out,'wb').write(b); print(out,len(b),'bytes'); dump(load(b))
    else: print(open(os.path.abspath(__file__)).read().split('\nimport ')[0])
