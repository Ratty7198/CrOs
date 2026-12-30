#pragma once
// No external scripts or assets; all browser activity stays on the local panel.
static const char CROW_TRANSFER_PAGE[] = R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>CroS File Transfer</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#c7c8bf;color:#242824;font:16px system-ui,sans-serif}main{max-width:640px;margin:48px auto;padding:0 16px}section{border:1px solid #484d46;box-shadow:3px 4px #777b72;background:#f3f2eb;padding:25px}h1{font-size:23px;margin:0 0 10px}label{display:block;font-weight:600;margin:18px 0 5px}input:not([type=checkbox]),button{font:inherit;padding:10px;border:1px solid #646961;background:#fff;color:#242824;max-width:100%}input:not([type=checkbox]){width:100%}button{background:#dce1d5;cursor:pointer;font-weight:bold}button:disabled{opacity:.5}progress{width:100%;height:20px;margin-top:15px}small{display:block;color:#52584e;margin-top:7px}pre{font:14px system-ui;white-space:pre-wrap;overflow-wrap:anywhere}footer{margin-top:16px;color:#424840;font-size:13px}
</style><main><section><h1>File Transfer</h1><p>Send files directly to your CrowPanel microSD card.</p>
<label for="folder">Destination folder</label><input id="folder" value="/roms" list="folders" spellcheck="false"><datalist id="folders"><option value="/"><option value="/roms"><option value="/music"><option value="/pictures"><option value="/notes"></datalist>
<label><input type="checkbox" id="mkdir" checked> Create missing folders</label>
<label for="files">Choose files</label><input id="files" type="file" multiple><small>Up to 128 MiB per file. Existing files are never overwritten.</small>
<p><button id="send">Upload files</button> <button id="cancel" disabled>Cancel</button></p><progress id="progress" value="0" max="100"></progress><pre id="status" role="status">Ready.</pre>
</section><footer>No login required. Anyone on the local network can upload while the server is running. Stop File Transfer when finished.</footer></main>
<script>
const $=id=>document.getElementById(id);let current=null,cancelled=false;
$('cancel').onclick=()=>{cancelled=true;if(current)current.abort();};
function upload(file,folder,mkdir){return new Promise((resolve,reject)=>{
const x=new XMLHttpRequest();current=x;x.open('POST','/upload');x.setRequestHeader('Content-Type','application/octet-stream');x.setRequestHeader('X-Crow-Upload','1');x.setRequestHeader('X-Crow-Folder',encodeURIComponent(folder));x.setRequestHeader('X-Crow-Name',encodeURIComponent(file.name));x.setRequestHeader('X-Crow-Mkdir',mkdir?'1':'0');
x.upload.onprogress=e=>{if(e.lengthComputable)$('progress').value=e.loaded/e.total*100;};
x.onload=()=>{current=null;if(x.status===201)resolve(x.responseText);else reject(Error(x.responseText||('HTTP '+x.status)));};
x.onerror=()=>{current=null;reject(Error('Connection closed. Check CrowPanel status and Wi-Fi.'));};x.onabort=()=>{current=null;reject(Error('Cancelled'));};x.send(file);
});}
$('send').onclick=async()=>{const files=Array.from($('files').files),folder=$('folder').value.trim(),mkdir=$('mkdir').checked;if(!folder.startsWith('/')||!files.length){$('status').textContent='Choose files and enter an absolute destination folder.';return;}
cancelled=false;$('send').disabled=true;$('cancel').disabled=false;let log='';
for(const f of files){if(cancelled)break;$('progress').value=0;$('status').textContent=log+'Uploading '+f.name+'...';
try{if(!f.size||f.size>128*1024*1024)throw Error('File must be 1 byte to 128 MiB');await upload(f,folder,mkdir);log+='Saved: '+f.name+'\n';$('progress').value=100;}catch(e){log+='Not saved: '+f.name+' — '+e.message+'\n';break;}}
$('status').textContent=log+(cancelled?'Cancelled.':'Finished.');$('send').disabled=false;$('cancel').disabled=true;};
</script></html>)HTML";
