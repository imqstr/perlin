import {world,system,BlockPermutation} from '@minecraft/server';
let dim,step=0,tries=0,t0=0;
const pos=(x,y,z)=>({x,y,z});const set=(p,name,states={})=>dim.getBlock(p).setPermutation(BlockPermutation.resolve('minecraft:'+name,states));
const ds=[pos(5,80,5),pos(9,80,5),pos(13,80,5),pos(17,80,5),pos(21,80,5)];
const read=p=>{let b=dim.getBlock(p);return {type:b.typeId,states:b.permutation.getAllStates()};};
const powers=ds.map((p,i)=>pos(p.x+1,p.y+(i===0?1:0),p.z));
const snapshot=()=>ds.map((p,i)=>i<2?[read(p),read(pos(p.x,p.y+1,p.z))]:read(p));
const interval=system.runInterval(()=>{try{
 if(!dim)dim=world.getDimension('overworld');
 if(step===0){if(!dim.getBlock(ds[0]))return;
 for(let i=0;i<ds.length;i++){let p=ds[i];set(pos(p.x,79,p.z),'stone');set(powers[i],'air');}
 for(let i=0;i<2;i++){let p=ds[i],n=i?'wooden_door':'iron_door';set(p,n,{direction:0,open_bit:false,upper_block_bit:false,door_hinge_bit:false});set(pos(p.x,81,p.z),n,{direction:0,open_bit:false,upper_block_bit:true,door_hinge_bit:false});}
 set(ds[2],'trapdoor',{direction:0,open_bit:false,upside_down_bit:false});set(ds[3],'fence_gate',{direction:0,open_bit:false,in_wall_bit:false});set(ds[4],'tnt');
 t0=system.currentTick;step++;return;}
 if(step===1&&system.currentTick-t0>=8){console.warn('AUTO_OPEN_BEFORE '+JSON.stringify(snapshot()));for(let p of powers)set(p,'redstone_block');t0=system.currentTick;step++;return;}
 if(step===2&&system.currentTick-t0>=8){console.warn('AUTO_OPEN_ON '+JSON.stringify(snapshot()));console.warn('AUTO_TNT '+JSON.stringify(dim.getEntities({location:ds[4],maxDistance:4}).map(e=>e.typeId)));for(let p of powers)set(p,'air');t0=system.currentTick;step++;return;}
 if(step===3&&system.currentTick-t0>=8){console.warn('AUTO_OPEN_OFF '+JSON.stringify(snapshot()));set(ds[2],'trapdoor',{direction:0,open_bit:true,upside_down_bit:false});t0=system.currentTick;step++;return;}
 if(step===4&&system.currentTick-t0>=8){console.warn('AUTO_OPEN_MANUAL '+JSON.stringify(snapshot()));console.warn('AUTOMATION_DONE');system.clearRun(interval);}
 }catch(e){if(++tries%10===1)console.warn('AUTO_ERROR '+String(e));if(tries>100)system.clearRun(interval);}},1);
