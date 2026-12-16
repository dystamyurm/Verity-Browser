const clock = document.querySelector<HTMLElement>("#clock");

function updateClock(): void {
  if (!clock) {
    return;
  }

  clock.textContent = new Intl.DateTimeFormat(undefined, {
    hour: "2-digit",
    minute: "2-digit",
    second: "2-digit",
  }).format(new Date());
}

updateClock();
window.setInterval(updateClock, 1000);
