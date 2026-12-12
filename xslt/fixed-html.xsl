<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:include href="fixed-svg.xsl"/>
  <xsl:output method="html" html-version="5" indent="no"/>
  <xsl:template match="/">
    <html lang="en">
      <head>
        <meta charset="utf-8"/>
        <meta name="viewport" content="width=device-width, initial-scale=1"/>
        <title><xsl:value-of select="publication/@title"/></title>
        <style>
          body { margin: 0; background: #eee; }
          main { padding: 1rem; }
          section { margin: 0 auto 1rem; max-width: 80rem; background: white; }
          section svg { display: block; width: 100%; height: auto; }
          @media print { main { padding: 0; } section { break-after: page; margin: 0; } }
        </style>
      </head>
      <body>
        <main aria-label="{publication/@title}">
          <xsl:for-each select="publication/layout/page">
            <section id="{@id}"><xsl:apply-templates select="." mode="fixed-svg"/></section>
          </xsl:for-each>
        </main>
      </body>
    </html>
  </xsl:template>
</xsl:stylesheet>
