import {world,system} from '@minecraft/server';
let stage=0, dim, since=0, retries=0;
const location={x:5,y:80,z:5};
const collect=()=>dim.getEntities({type:'minecraft:item',location,maxDistance:8});
function clear(){for(const e of collect())e.remove();}
function loot(path){return dim.runCommand(`loot spawn 5 80 5 loot "${path}"`);}
const run=system.runInterval(()=>{try{
 if(!dim)dim=world.getDimension('overworld');if(!dim.getBlock(location))return;
 if(stage===0){dim.runCommand('fill 2 79 2 8 79 8 stone');clear();loot('perlite_test/durability');since=system.currentTick;stage++;return;}
 if(system.currentTick-since<3)return;
 if(stage===1){const result=collect().map(e=>{const s=e.getComponent('minecraft:item').itemStack;const d=s.getComponent('minecraft:durability');return {item:s.typeId,damage:d?.damage,max:d?.maxDurability};});if(result.length!==1)throw Error('durability loot result count '+result.length);console.warn('AUTO_LOOT_DAMAGE '+JSON.stringify(result));clear();loot('perlite_test/metadata');since=system.currentTick;stage++;return;}
 if(stage===2){const result=collect().map(e=>{const s=e.getComponent('minecraft:item').itemStack;let ench=[];try{ench=s.getComponent('minecraft:enchantable')?.getEnchantments()?.map(v=>({id:v.type.id,level:v.level}))||[];}catch(_){}return {item:s.typeId,count:s.amount,enchants:ench};}).sort((a,b)=>a.item.localeCompare(b.item));if(result.length!==3)throw Error('metadata loot result count '+result.length);console.warn('AUTO_LOOT_METADATA '+JSON.stringify(result));clear();loot('chests/spawn_bonus_chest');since=system.currentTick;stage++;return;}
 if(stage===3){const result=collect().map(e=>{const s=e.getComponent('minecraft:item').itemStack;return {item:s.typeId,count:s.amount};}).sort((a,b)=>a.item.localeCompare(b.item));console.warn('AUTO_LOOT_BONUS '+JSON.stringify(result));clear();loot('perlite_test/legacy');since=system.currentTick;stage++;return;}
 if(stage===4){const result=collect().map(e=>{const s=e.getComponent('minecraft:item').itemStack;return {item:s.typeId,count:s.amount};}).sort((a,b)=>a.item.localeCompare(b.item));console.warn('AUTO_LOOT_LEGACY '+JSON.stringify(result));console.warn('AUTOMATION_DONE');system.clearRun(run);}
}catch(e){if(++retries%10===1)console.warn('AUTO_ERROR '+String(e));if(retries>100)system.clearRun(run);}},1);
