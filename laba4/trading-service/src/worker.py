import asyncio
import signal
import sys
from datetime import datetime
from typing import Dict, Any

from brokers.base import MessageBroker, WhoNow
from brokers.factory_brokers import get_broker

running = True
broker: MessageBroker = None


def signal_handler(signum, frame):
    """Обработка SIGTERM для graceful shutdown"""
    global running
    print(f"\n🛑 Получен сигнал {signum}, завершаю работу...")
    running = False


async def process_order(event: Dict[str, Any]):
    """Обработка события создания ордера"""
    order_data = event.get("order", {})
    order_id = order_data.get("id", "unknown")
    order_type = order_data.get("type", "unknown")
    side = order_data.get("side", "unknown")
    amount = order_data.get("amount", 0)
    price = order_data.get("price", 0)

    print(f"⚙️  Worker обрабатывает ордер {order_id}: {side} {amount} BTC")

    await asyncio.sleep(0.1)

    if order_type == "market":
        print(f"✅ Рыночный ордер {order_id} исполнен")
    else:
        print(f"📋 Лимитный ордер {order_id} создан по цене {price}")


async def consume_orders():
    """Слушает очередь ордеров"""
    global broker, running

    await broker.connect(WhoNow.consumer, topic="orders")
    print("✅ Worker подключён к брокеру, слушаю топик 'orders'")

    async def callback(message):
        if not running:
            return
        await process_order(message)

    try:
        # aiokafka consumer сам по себе бесконечный цикл.
        # Мы просто ждем, пока флаг running не станет False.
        while running:
            try:
                msg = await asyncio.wait_for(broker._consumer.getone(), timeout=1.0)
                await callback(msg.value)
            except asyncio.TimeoutError:
                continue
            except Exception as e:
                print(f"❌ Ошибка потребления: {e}")
                break
    finally:
        await broker.disconnect(WhoNow.consumer)


async def main():
    global broker, running

    signal.signal(signal.SIGTERM, signal_handler)
    signal.signal(signal.SIGINT, signal_handler)

    broker = get_broker()
    print("🚀 Worker Service запущен")

    try:
        await consume_orders()
    except KeyboardInterrupt:
        print("\n⌨️  Получен KeyboardInterrupt")
    finally:
        running = False
        print("🛑 Worker Service остановлен")


if __name__ == "__main__":
    asyncio.run(main())