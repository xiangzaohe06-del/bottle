"""Enforce a streaming request bound before multipart can spool an unlimited body."""
from starlette.responses import JSONResponse
from starlette.exceptions import HTTPException


class BodyTooLarge(HTTPException):
    def __init__(self):
        super().__init__(413,'Request too large')


class BodyLimit:
    def __init__(self,app,limit):
        self.app,self.limit=app,limit

    async def __call__(self,scope,receive,send):
        if scope['type']!='http':
            return await self.app(scope,receive,send)
        total=0;started=False;exceeded=False;replacement_sent=False
        async def bounded_receive():
            nonlocal total,exceeded
            message=await receive()
            if message['type']=='http.request':
                total+=len(message.get('body',b''))
                if total>self.limit:
                    exceeded=True
                    raise BodyTooLarge()
            return message
        async def tracked_send(message):
            nonlocal started,replacement_sent
            # Body parsers may convert receive exceptions into a generic 400.
            # Preserve the transport-level 413 and discard that parser response.
            if exceeded:
                if not replacement_sent:
                    replacement_sent=True;started=True
                    await JSONResponse(status_code=413,content={'detail':'Request too large'})(scope,receive,send)
                return
            if message['type']=='http.response.start':started=True
            await send(message)
        try:
            await self.app(scope,bounded_receive,tracked_send)
        except BodyTooLarge:
            if not started:
                await JSONResponse(status_code=413,content={'detail':'Request too large'})(scope,receive,send)
            else:raise
