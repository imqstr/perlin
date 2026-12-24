import {world,system,BlockPermutation,ItemStack} from '@minecraft/server';
let dim,stage=0,t=0,retries=0;
const pos=(x,y,z)=>({x,y,z});
const set=(p,id,states={})=>dim.getBlock(p).setPermutation(BlockPermutation.resolve('minecraft:'+id,states));
const inv=p=>dim.getBlock(p).getComponent('minecraft:inventory')?.container;
const a=pos(5,80,5),b=pos(9,80,5),ac=pos(6,80,5),bc=pos(10,80,5),ap=pos(5,79,5),bp=pos(9,79,5);
const items=p=>Array.from({length:inv(p).size},(_,i)=>{const s=inv(p).getItem(i);return s?[s.typeId,s.amount]:null});
const snapshot=()=>[a,b].map(p=>({states:dim.getBlock(p).permutation.getAllStates()}));
const interval=system.runInterval(()=>{try{
 if(!dim)dim=world.getDimension('overworld');if(!dim.getBlock(a))return;
 if(stage===0){
  for(const p of [a,b])set(p,'crafter',{orientation:'east_up',crafting:false,triggered_bit:false});
  set(ac,'chest');set(bc,'chest');
  dim.runCommand('replaceitem block 5 80 5 slot.container 0 oak_log 2');
  dim.runCommand('replaceitem block 9 80 5 slot.container 0 oak_planks 2');dim.runCommand('replaceitem block 9 80 5 slot.container 3 oak_planks 2');
  const c=dim.getBlock(b).getComponent('minecraft:crafter');
  let disabled=false;
  if(c&&typeof c.setSlotDisabled==='function'){c.setSlotDisabled(8,true);disabled=true;}
  else if(typeof inv(b)?.setSlotDisabled==='function'){inv(b).setSlotDisabled(8,true);disabled=true;}
  console.warn('AUTO_CRAFTER_INITIAL '+JSON.stringify([{disabled,states:dim.getBlock(a).permutation.getAllStates()}]));
  t=system.currentTick;stage++;return;
 }
 if(stage===1&&system.currentTick-t>=2){set(ap,'redstone_block');set(bp,'redstone_block');t=system.currentTick;stage++;return;}
 if(stage===2&&system.currentTick-t>=8){console.warn('AUTO_CRAFTER_PULSE '+JSON.stringify([{machines:snapshot(),outputs:[items(ac),items(bc)]}]));t=system.currentTick;stage++;return;}
 if(stage===3&&system.currentTick-t>=20){console.warn('AUTO_CRAFTER_HELD '+JSON.stringify([{machines:snapshot(),outputs:[items(ac),items(bc)]}]));set(ap,'air');set(bp,'air');t=system.currentTick;stage++;return;}
 if(stage===4&&system.currentTick-t>=4){set(ap,'redstone_block');set(bp,'redstone_block');t=system.currentTick;stage++;return;}
 if(stage===5&&system.currentTick-t>=20){console.warn('AUTO_CRAFTER_SECOND '+JSON.stringify([{machines:snapshot(),outputs:[items(ac),items(bc)]}]));console.warn('AUTOMATION_DONE');system.clearRun(interval);}
}catch(e){if(++retries%10===1)console.warn('AUTO_ERROR '+String(e));if(retries>100)system.clearRun(interval);}},1);
