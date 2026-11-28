# GameHub para Windows - ponto de entrada (o .exe começa aqui)
import sys

if "--display-guard" in sys.argv:
    from gamehub_app.monitors import guard
    guard()
else:
    from gamehub_app.main import main
    sys.exit(main())
