import {world,system,BlockPermutation,ItemStack} from '@minecraft/server';
let dim,step=0,tries=0,t0=0;
const pos=(x,y,z)=>({x,y,z});
const set=(p,name,states={})=>dim.getBlock(p).setPermutation(BlockPermutation.resolve('minecraft:'+name,states));
const inv=p=>dim.getBlock(p).getComponent('minecraft:inventory').container;
const read=p=>{const b=dim.getBlock(p),c=b.getComponent('minecraft:inventory')?.container;return {type:b.typeId,states:b.permutation.getAllStates(),items:c?Array.from({length:c.size},(_,i)=>{const s=c.getItem(i);return s?[s.typeId,s.amount]:null}):undefined};};
const ds=[pos(5,80,5),pos(9,80,5),pos(13,80,5),pos(17,80,5),pos(21,80,5)];
const fronts=ds.map(p=>pos(p.x+1,p.y,p.z));const powers=ds.map(p=>pos(p.x,p.y+1,p.z));
const items=['water_bucket','bucket','cow_spawn_egg','flint_and_steel','lava_bucket'];
const interval=system.runInterval(()=>{try{
 if(!dim)dim=world.getDimension('overworld');
 if(step===0){if(!dim.getBlock(ds[0]))return;
  for(let i=0;i<ds.length;i++){set(ds[i],'dispenser',{facing_direction:5,triggered_bit:false});set(powers[i],'air');set(pos(fronts[i].x,79,5),'stone');set(fronts[i],i===1?'water':i===4?'stone':'air',i===1?{liquid_depth:0}:{});for(const [dx,dz] of [[1,0],[0,1],[0,-1]])set(pos(fronts[i].x+dx,80,5+dz),'stone');inv(ds[i]).setItem(0,new ItemStack('minecraft:'+items[i],i===1?2:1));}
  t0=system.currentTick;step++;return;}
 if(step===1 && system.currentTick-t0>=5){for(const p of powers)set(p,'redstone_block');t0=system.currentTick;step++;return;}
 if(step===2 && system.currentTick-t0>=12){console.warn('AUTO_DISP '+JSON.stringify(ds.map((p,i)=>({machine:read(p),target:read(fronts[i]),entities:dim.getEntities({location:fronts[i],maxDistance:1.8}).map(e=>e.typeId)}))));console.warn('AUTOMATION_DONE');system.clearRun(interval);}
 }catch(e){if(++tries%10===1)console.warn('AUTO_ERROR '+String(e));if(tries>100)system.clearRun(interval);}},1);
