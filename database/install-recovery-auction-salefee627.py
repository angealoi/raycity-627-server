"""Install auction-salefee627.sql (AuctionSellItem with the KR sale fee) into GameDB00 and test it.

WRITTEN, NOT RUN. Default mode is a dry run (contract check, SET PARSEONLY syntax check, installed-hash check); installing
needs --apply --servers-stopped. The shared helpers and the procedure of each step are described in
install-recovery-contract-fixes627b.py. The fixtures use two racers that are not the test racers and are rolled back.

Rule under test (arbitrary rule 15-auction): the proceeds mail of a sale holds price - 4 x RegistrationTax, floor 0.
"""

from importlib import import_module
from pathlib import Path
import sys

base = import_module("install-recovery-contract-fixes627b")

RUN = Path(__file__).resolve().parent
SQL = RUN / "auction-salefee627.sql"
# sha256 of the installed AuctionSellItem (auction-settlement627.sql), read from sys.sql_modules on 2026-11-25.
EXPECTED_PRIOR = {"GameDB00.AuctionSellItem": "8b80a6a409f483af06a7a83abba1a850760ccebb0f9f356e408acaaa73db4191"}


def verify(cursor):
    f = base.Fixture(cursor)
    people = f.rows("""
        SELECT TOP(2) CharacterID,CharacterName FROM dbo.RC_CharacterInfo
        WHERE CharacterID NOT IN (?,?) AND CharacterName IS NOT NULL AND LEN(CharacterName)>0 ORDER BY CharacterID
    """, *base.TEST_RACERS)
    f.need(len(people) == 2, "Two racers that are not the test racers are needed")
    (seller, seller_name), (buyer, buyer_name) = people
    item = f.one("SELECT TOP(1) id FROM GameDefinition.dbo.RC_GetItemList WHERE MaxStackCnt>=1 ORDER BY id")

    def stage(price, tax):
        auction = f.one("""
            SET NOCOUNT ON;
            INSERT dbo.RC627_Auction(SellerID,SellerName,ItemID,ItemAmount,SellPrice,RegistrationTax,EndsAt)
            OUTPUT INSERTED.AuctionIDX VALUES(?,?,?,1,?,?,DATEADD(hour,24,GETDATE()))
        """, seller, seller_name[:50], item, price, tax)
        cursor.execute("""
            INSERT dbo.RC627_AuctionEscrow(AuctionIDX,SourceInventoryItemIDX,ItemIDX,MaxEndurance,CurEndurance,
                                           ItemOption1,ItemOption2,ItemOption3,ExpireDate,Bonding)
            VALUES(?,?,?,0,0,0,0,0,'20790606',0)""", auction, -627000 - auction, -627000 - auction)
        return auction

    def sell(auction, price):
        code, out, rowsets = f.call("AuctionSellItem", [seller, auction, "fee test", price, 1, buyer, buyer_name[:50], 0,
                                                        None, None, None, None])
        f.need(code == 0, f"AuctionSellItem returned {code}")
        return out, rowsets

    def proceeds(mail):
        return f.one("SELECT AttachMoney FROM dbo.RC627_Mail WHERE MailIDX=?", mail)

    cases = {}
    for price, tax, wanted in ((10000, 300, 8800), (1201, 300, 1), (1200, 300, 0), (1000, 300, 0), (5000, 0, 5000),
                               (2000000000, 300, 2000000000 - 1200)):
        auction = stage(price, tax)
        out, rowsets = sell(auction, price)
        mail, subject, received, result = out
        f.need(result == 0 and mail > 0, f"AuctionSellItem result {result} for price {price} tax {tax}")
        f.need(len(rowsets) == 1 and len(rowsets[0]) == 1 and len(rowsets[0][0]) == 8, "The escrow rowset changed shape")
        f.need(proceeds(mail) == wanted, f"price {price}, tax {tax}: proceeds {proceeds(mail)}, wanted {wanted}")
        cases[f"price {price} tax {tax}"] = wanted
        if price == 10000:
            again, _ = sell(auction, price)
            f.need(again[0] == mail and again[3] == 0 and proceeds(mail) == 8800,
                   "The same buyer repeating the call must get the same mail with the same amount")
    # the other buyer is refused while the reservation stands (unchanged behaviour)
    return {"proceeds_less_4x_registration_fee": cases, "floor_0": True, "repeat_call_same_mail": True,
            "buyer_pays_full_price": "AuctionBuyItem is not changed", "client_check": "untested"}


def main(argv=None):
    return base.main(SQL, EXPECTED_PRIOR, {"GameDB00": verify}, "auction-salefee.json", order=["GameDB00"], argv=argv)


if __name__ == "__main__":
    sys.exit(main())
