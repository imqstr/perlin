import {world,system,BlockPermutation,ItemStack} from '@minecraft/server';
let dim,stage=0,t=0,retries=0;
const p={x:5,y:80,z:5},q={x:9,y:80,z:5},h={x:5,y:79,z:5};
const pos=(x,y,z)=>({x,y,z});
const set=(p,id,states={})=>dim.getBlock(p).setPermutation(BlockPermutation.resolve('minecraft:'+id,states));
const inv=p=>dim.getBlock(p).getComponent('minecraft:inventory')?.container;
const interval=system.runInterval(()=>{try{
 if(!dim)dim=world.getDimension('overworld');if(!dim.getBlock(p))return;
 if(stage===0){
  set(h,'hopper',{facing_direction:0,toggle_bit:false});set(pos(5,78,5),'stone');
  set(p,'purple_shulker_box');set(q,'undyed_shulker_box');set(pos(q.x,q.y-1,q.z),'stone');
  const item=new ItemStack('minecraft:diamond',5);item.nameTag='portable';inv(p).setItem(4,item);inv(q).setItem(2,item);
  const a=pos(12,80,5),b=pos(13,80,5);set(a,'chest',{'minecraft:cardinal_direction':'north'});set(b,'chest',{'minecraft:cardinal_direction':'north'});inv(a).setItem(2,item);
  console.warn('AUTO_STORAGE '+JSON.stringify([{boxSlots:inv(p).size,otherBox:inv(q).size,chestA:inv(a).size,chestB:inv(b).size}]));t=system.currentTick;stage++;return;
 }
 if(stage===1&&system.currentTick-t>=5){dim.runCommand('setblock 9 80 5 air destroy');t=system.currentTick;stage++;return;}
 if(stage===2&&system.currentTick-t>=3){
  const items=dim.getEntities({location:q,maxDistance:3,type:'minecraft:item'}).map(e=>{const s=e.getComponent('minecraft:item')?.itemStack;return s?[s.typeId,s.amount]:null;}).filter(Boolean);
  console.warn('AUTO_PORTABLE '+JSON.stringify(items));console.warn('AUTOMATION_DONE');system.clearRun(interval);
 }
}catch(e){if(++retries%10===1)console.warn('AUTO_ERROR '+String(e));if(retries>100)system.clearRun(interval);}},1);
