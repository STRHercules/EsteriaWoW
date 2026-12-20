"""Offline checks: python test_bot.py"""
from bot import DISCORD_LIMIT, GAME_TEXT_LIMIT, Limiter, batches, from_game, to_game

assert from_game("wts |cffa335ee|Hitem:19019:0:0|h[Thunderfury]|h|r 5g") == r"wts [Thunderfury] 5g"
assert from_game("|TInterface\\Icons\\x:16|thi a||b *bold*") == r"hi a\|b \*bold\*"

assert to_game("hi\nthere\t <:kek:12345> 😀") == "hi there :kek: :grinning_face:"
assert to_game("❤️ ok\u200b") == "❤ ok"
assert to_game("naïve 你好") == "naïve 你好"
assert len(to_game("x" * 2000)) == GAME_TEXT_LIMIT

rows = [(n, "Zach", "y" * 250) for n in range(50)]
out = list(batches(rows))
assert [i for ids, _ in out for i in ids] == list(range(50))
assert all(len(text) <= DISCORD_LIMIT for _, text in out) and len(out) < 10
assert list(batches([])) == []

burst = Limiter(2, 610)
assert [burst.take(t) for t in (0, 1, 2, 609, 611)] == [True, True, False, False, True]
spread = Limiter(2, 610, 305)
assert [spread.take(t) for t in (0, 10, 305, 400, 611)] == [True, False, True, False, True]
print("ok")
