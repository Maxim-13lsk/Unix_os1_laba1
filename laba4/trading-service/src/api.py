from fastapi import FastAPI, WebSocket, WebSocketDisconnect, HTTPException
from fastapi.responses import HTMLResponse
from pydantic import BaseModel
from typing import Optional, List
from pathlib import Path
import asyncio
import time
from datetime import datetime
from enum import Enum
import uvicorn
from contextlib import asynccontextmanager

from brokers.base import MessageBroker, WhoNow
from brokers.factory_brokers import get_broker


# === МОДЕЛИ ДАННЫХ ===
class OrderSide(str, Enum):
    BUY = "buy"
    SELL = "sell"


class OrderType(str, Enum):
    MARKET = "market"
    LIMIT = "limit"


class Order(BaseModel):
    id: str
    user_id: str
    side: OrderSide
    type: OrderType
    amount: float
    price: Optional[float] = None
    status: str = "pending"
    created_at: datetime
    executed_at: Optional[datetime] = None
    executed_price: Optional[float] = None


class Candle(BaseModel):
    time: int
    open: float
    high: float
    low: float
    close: float
    volume: float


class TradingState:
    def __init__(self):
        self.current_price = 65000.0
        self.candles: List[Candle] = []
        self.orders: List[Order] = []
        self.websocket_clients: List[WebSocket] = []
        self.last_candle_time = int(time.time())
        self.current_candle = None


state = TradingState()


@asynccontextmanager
async def lifespan(app: FastAPI):
    app.state.broker = get_broker()
    await app.state.broker.connect(WhoNow.producer)

    app.state.candle_task = asyncio.create_task(generate_candles_loop())

    print("✅ API Service запущен")
    yield

    app.state.candle_task.cancel()
    await app.state.broker.disconnect(WhoNow.producer)
    print("🛑 API Service остановлен")


app = FastAPI(
    title="Trading API Service",
    description="HTTP API для трейдинга",
    lifespan=lifespan,
)


class CreateOrderRequest(BaseModel):
    user_id: str = "user_001"
    side: OrderSide
    type: OrderType
    amount: float
    price: Optional[float] = None


@app.post("/api/orders", response_model=Order)
async def create_order(request: CreateOrderRequest):
    if request.type == OrderType.LIMIT and request.price is None:
        raise HTTPException(400, "Для лимитного ордера нужна цена")
    if request.amount <= 0:
        raise HTTPException(400, "Количество должно быть > 0")

    order_id = f"ORD-{len(state.orders) + 1:06d}"
    order = Order(
        id=order_id,
        user_id=request.user_id,
        side=request.side,
        type=request.type,
        amount=request.amount,
        price=request.price if request.type == OrderType.LIMIT else None,
        status="pending",
        created_at=datetime.now(),
    )

    event = {
        "event_type": "order.created",
        "order": order.model_dump(),
    }
    await app.state.broker.publish("orders", event)
    state.orders.append(order)
    return order


@app.get("/api/orders", response_model=List[Order])
async def get_orders(user_id: Optional[str] = None):
    if user_id:
        return [o for o in state.orders if o.user_id == user_id]
    return state.orders


@app.get("/api/candles", response_model=List[Candle])
async def get_candles():
    return state.candles + ([state.current_candle] if state.current_candle else [])


@app.get("/api/price")
async def get_current_price():
    return {"price": state.current_price, "timestamp": int(time.time())}


# === WEBSOCKET ===
@app.websocket("/ws/candles")
async def websocket_candles(websocket: WebSocket):
    await websocket.accept()
    state.websocket_clients.append(websocket)
    try:
        while True:
            await websocket.receive_text()
    except WebSocketDisconnect:
        state.websocket_clients.remove(websocket)


async def generate_candles_loop():
    import random
    while True:
        # Эмуляция изменения цены
        state.current_price += random.gauss(0, 50)
        now = int(time.time())

        if now - state.last_candle_time >= 60:
            state.candles.append(state.current_candle)
            state.current_candle = Candle(
                time=now, open=state.current_price, high=state.current_price,
                low=state.current_price, close=state.current_price, volume=0
            )
            state.last_candle_time = now
        else:
            state.current_candle.close = state.current_price
            state.current_candle.high = max(state.current_candle.high, state.current_price)
            state.current_candle.low = min(state.current_candle.low, state.current_price)

        message = {"type": "candle_update", "data": state.current_candle.model_dump()}
        disconnected = []
        for ws in state.websocket_clients:
            try:
                await ws.send_json(message)
            except:
                disconnected.append(ws)
        for ws in disconnected:
            state.websocket_clients.remove(ws)

        await asyncio.sleep(1)


@app.get("/", response_class=HTMLResponse)
async def serve_frontend():
    html_path = Path(__file__).parent / "index.html"  # ИСПРАВЛЕНО: __file__
    with open(html_path, "r", encoding="utf-8") as f:
        return HTMLResponse(content=f.read())


if __name__ == "__main__":
    uvicorn.run(app, host="0.0.0.0", port=8000)