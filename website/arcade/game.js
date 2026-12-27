const canvas = document.getElementById("game");
const ctx = canvas.getContext("2d");

const scoreText = document.getElementById("score");
const livesText = document.getElementById("lives");
const bestText = document.getElementById("best");
const overlay = document.getElementById("overlay");
const overlayTitle = document.getElementById("overlay-title");
const overlayText = document.getElementById("overlay-text");
const startButton = document.getElementById("start");

const WIDTH = canvas.width;
const HEIGHT = canvas.height;

let score = 0;
let lives = 5;
let best = Number(localStorage.getItem("lovecArcadeBest") || 0);
let running = false;
let basket = { x: WIDTH / 2 - 45, y: HEIGHT - 55, width: 90, height: 24 };
let stars = [];
let particles = [];
let keys = {};
let spawnTimer = 0;
let lastTime = 0;

bestText.textContent = best;

function resetGame() {
    score = 0;
    lives = 5;
    stars = [];
    particles = [];
    spawnTimer = 0;
    basket.x = WIDTH / 2 - basket.width / 2;
    updateStats();
}

function updateStats() {
    scoreText.textContent = score;
    livesText.textContent = lives;
    bestText.textContent = best;
}

function startGame() {
    resetGame();
    running = true;
    overlay.classList.add("hidden");
    lastTime = performance.now();
}

startButton.addEventListener("click", startGame);

function endGame() {
    running = false;

    if (score > best) {
        best = score;
        localStorage.setItem("lovecArcadeBest", best);
    }

    updateStats();
    overlayTitle.textContent = "Game Over!";
    overlayText.textContent = `You caught ${score} stars. Want another round?`;
    startButton.textContent = "Play Again";
    overlay.classList.remove("hidden");
}

function makeStar() {
    stars.push({
        x: 25 + Math.random() * (WIDTH - 50),
        y: -20,
        size: 9 + Math.random() * 8,
        speed: 160 + Math.random() * 100 + score * 2
    });
}

function makeParticles(x, y) {
    for (let i = 0; i < 9; i++) {
        particles.push({
            x,
            y,
            vx: (Math.random() - 0.5) * 180,
            vy: (Math.random() - 0.5) * 180,
            life: 0.5
        });
    }
}

function drawStar(x, y, radius) {
    ctx.save();
    ctx.translate(x, y);
    ctx.fillStyle = "#ffd65a";
    ctx.shadowColor = "#ffd65a";
    ctx.shadowBlur = 15;
    ctx.beginPath();

    for (let i = 0; i < 10; i++) {
        const r = i % 2 === 0 ? radius : radius * 0.45;
        const angle = i * Math.PI / 5 - Math.PI / 2;
        const px = Math.cos(angle) * r;
        const py = Math.sin(angle) * r;

        if (i === 0) ctx.moveTo(px, py);
        else ctx.lineTo(px, py);
    }

    ctx.closePath();
    ctx.fill();
    ctx.restore();
}

function drawBackground() {
    ctx.fillStyle = "#080b18";
    ctx.fillRect(0, 0, WIDTH, HEIGHT);

    ctx.fillStyle = "#ffffff";
    for (let i = 0; i < 65; i++) {
        const x = (i * 137) % WIDTH;
        const y = (i * 79) % HEIGHT;
        ctx.globalAlpha = 0.2 + (i % 4) * 0.15;
        ctx.fillRect(x, y, 2, 2);
    }
    ctx.globalAlpha = 1;
}

function drawBasket() {
    ctx.fillStyle = "#e63243";
    ctx.beginPath();
    ctx.roundRect(basket.x, basket.y, basket.width, basket.height, 7);
    ctx.fill();

    ctx.strokeStyle = "#ff9a9a";
    ctx.lineWidth = 3;
    ctx.beginPath();
    ctx.arc(
        basket.x + basket.width / 2,
        basket.y + 5,
        27,
        Math.PI,
        0
    );
    ctx.stroke();
}

function update(delta) {
    const moveSpeed = 420;

    if (keys.ArrowLeft || keys.a || keys.A) basket.x -= moveSpeed * delta;
    if (keys.ArrowRight || keys.d || keys.D) basket.x += moveSpeed * delta;

    basket.x = Math.max(0, Math.min(WIDTH - basket.width, basket.x));

    spawnTimer += delta;
    const spawnInterval = Math.max(0.32, 0.9 - score * 0.008);

    if (spawnTimer >= spawnInterval) {
        makeStar();
        spawnTimer = 0;
    }

    for (let i = stars.length - 1; i >= 0; i--) {
        const star = stars[i];
        star.y += star.speed * delta;

        const caught =
            star.y + star.size >= basket.y &&
            star.y - star.size <= basket.y + basket.height &&
            star.x >= basket.x &&
            star.x <= basket.x + basket.width;

        if (caught) {
            score += 1;
            makeParticles(star.x, star.y);
            stars.splice(i, 1);
            updateStats();
        } else if (star.y - star.size > HEIGHT) {
            lives -= 1;
            stars.splice(i, 1);
            updateStats();

            if (lives <= 0) {
                endGame();
                return;
            }
        }
    }

    for (let i = particles.length - 1; i >= 0; i--) {
        const p = particles[i];
        p.x += p.vx * delta;
        p.y += p.vy * delta;
        p.life -= delta;

        if (p.life <= 0) particles.splice(i, 1);
    }
}

function draw() {
    drawBackground();

    for (const star of stars) {
        drawStar(star.x, star.y, star.size);
    }

    for (const p of particles) {
        ctx.globalAlpha = Math.max(0, p.life * 2);
        ctx.fillStyle = "#ffd65a";
        ctx.fillRect(p.x, p.y, 5, 5);
    }
    ctx.globalAlpha = 1;

    drawBasket();

    ctx.fillStyle = "#ffffff";
    ctx.font = "16px Arial";
    ctx.fillText("CATCH THE STARS!", 22, 32);
}

function gameLoop(time) {
    const delta = Math.min((time - lastTime) / 1000 || 0, 0.04);
    lastTime = time;

    if (running) update(delta);
    draw();

    requestAnimationFrame(gameLoop);
}

document.addEventListener("keydown", event => {
    keys[event.key] = true;

    if (["ArrowLeft", "ArrowRight", " "].includes(event.key)) {
        event.preventDefault();
    }
});

document.addEventListener("keyup", event => {
    keys[event.key] = false;
});

function moveBasket(event) {
    if (!running) return;

    const rect = canvas.getBoundingClientRect();
    const pointerX = (event.clientX - rect.left) * WIDTH / rect.width;
    basket.x = Math.max(
        0,
        Math.min(WIDTH - basket.width, pointerX - basket.width / 2)
    );
}

canvas.addEventListener("pointerdown", event => {
    canvas.setPointerCapture(event.pointerId);
    moveBasket(event);
});

canvas.addEventListener("pointermove", event => {
    if (event.buttons > 0) moveBasket(event);
});

requestAnimationFrame(gameLoop);
