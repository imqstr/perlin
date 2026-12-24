import {world,system,BlockPermutation,ItemStack} from '@minecraft/server';
let dim,step=0,tries=0,t0=0;
const pos=(x,y,z)=>({x,y,z});
const set=(p,name,states={})=>dim.getBlock(p).setPermutation(BlockPermutation.resolve('minecraft:'+name,states));
const inv=p=>dim.getBlock(p).getComponent('minecraft:inventory').container;
const read=p=>{const b=dim.getBlock(p),c=inv(p);return {type:b.typeId,states:b.permutation.getAllStates(),items:Array.from({length:c.size},(_,i)=>{const s=c.getItem(i);return s?[s.typeId,s.amount]:null})};};
const h=pos(5,80,5),a=pos(5,81,5),b=pos(5,79,5),r=pos(6,80,5),d=pos(9,80,5),o=pos(10,80,5),q=pos(9,79,5);
const interval=system.runInterval(()=>{try{
 if(!dim)dim=world.getDimension('overworld');
 if(step===0){if(!dim.getBlock(h))return;set(a,'chest');set(b,'chest');set(h,'hopper',{facing_direction:0,toggle_bit:false});set(r,'air');inv(a).setItem(0,new ItemStack('minecraft:cobblestone',10));set(d,'dropper',{facing_direction:5,triggered_bit:false});set(o,'chest');set(q,'air');inv(d).setItem(3,new ItemStack('minecraft:diamond',5));t0=system.currentTick;step++;return;}
 if(step===1 && system.currentTick-t0>=24){console.warn('AUTO_HOPPER '+JSON.stringify([read(a),read(h),read(b)]));set(r,'redstone_block');set(q,'redstone_block');step++;t0=system.currentTick;return;}
 if(step===2 && system.currentTick-t0>=24){console.warn('AUTO_LOCKED '+JSON.stringify([read(a),read(h),read(b)]));console.warn('AUTO_DROPPER '+JSON.stringify([read(d),read(o)]));set(r,'air');set(q,'air');step++;t0=system.currentTick;return;}
 if(step===3 && system.currentTick-t0>=8){set(q,'redstone_block');step++;t0=system.currentTick;return;}
 if(step===4 && system.currentTick-t0>=16){console.warn('AUTO_DROPPER2 '+JSON.stringify([read(d),read(o)]));console.warn('AUTOMATION_DONE');system.clearRun(interval);}
 }catch(e){if(++tries%10===1)console.warn('AUTO_ERROR '+String(e));if(tries>100)system.clearRun(interval);}},1);
