new QWebChannel(qt.webChannelTransport, channel => {
  const backend=channel.objects.chip;
  backend.request("state","{}", raw => {
    try {
      const result=JSON.parse(raw);
      if(result.error) throw new Error(result.error);
      window.startSpikeEditor(backend,result.state);
    } catch(error) {
      const main=document.querySelector("main");main.replaceChildren();
      const message=document.createElement("p");message.textContent=error.message+" — Use Open configuration above.";main.append(message);
    }
  });
});
